/*
 * Purpose: Offline tests for update/power parsing, fetchers, and token checks.
 * Ownership: Each test owns its fetcher, models, and loopback mock server.
 * Threading: Test thread plus ps_mock_server's local listener thread.
 * Lifetime: Mock and responses are stack values stopped before return.
 * Related: net/ps_updates_net.h, tests/ps_test_util.h.
 */
#include <stdio.h>
#include <string.h>

#include "net/ps_updates_net.h"
#include "ps_test_util.h"

static const ps_update_component *find_component(const ps_update_status *updates,
                                                 const char *name) {
    uint8_t index;
    for (index = 0; index < updates->count; index++) {
        if (strcmp(updates->components[index].name, name) == 0) {
            return &updates->components[index];
        }
    }
    return NULL;
}

static void test_configure_token_validation(void) {
    ps_updates_fetcher fetcher;
    char long_token[PS_HTTP_MAX_TOKEN + 1];
    ps_updates_fetcher_init(&fetcher);
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "http://127.0.0.1:1", "valid-token", NULL) ==
             PS_OK);
    PS_CHECK(strcmp(fetcher.token, "valid-token") == 0);
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\r\nX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(strcmp(fetcher.token, "valid-token") == 0);
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\nX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\rX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "http://127.0.0.1:1", NULL, NULL) == PS_OK);
    PS_CHECK(fetcher.token[0] == '\0');
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "http://127.0.0.1:1", "", NULL) == PS_OK);
    PS_CHECK(fetcher.token[0] == '\0');
    memset(long_token, 'a', sizeof(long_token));
    long_token[PS_HTTP_MAX_TOKEN] = '\0';
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "http://127.0.0.1:1", long_token, NULL) ==
             PS_ERR_INVALID);
    long_token[PS_HTTP_MAX_TOKEN - 1] = '\0';
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "http://127.0.0.1:1", long_token, NULL) ==
             PS_OK);
    PS_CHECK(strlen(fetcher.token) == PS_HTTP_MAX_TOKEN - 1);
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, "ftp://127.0.0.1", "token", NULL) ==
             PS_ERR_UNSUPPORTED);
}

static void test_parse_component_states(void) {
    static char json[] =
        "{\"result\":{\"version_info\":{"
        "\"klipper\":{\"version\":\"v1\",\"remote_version\":\"v2\",\"commits_behind\":3},"
        "\"moonraker\":{\"version\":\"m1\",\"remote_version\":\"m1\"},"
        "\"system\":{\"version\":\"s1\",\"remote_version\":\"s2\",\"dirty\":true},"
        "\"invalid_one\":{\"version\":\"i1\",\"remote_version\":\"i2\",\"invalid\":true},"
        "\"corrupt_one\":{\"version\":\"c1\",\"remote_version\":\"c1\",\"corrupt\":true},"
        "\"not_valid\":{\"version\":\"n1\",\"remote_version\":\"n1\",\"is_valid\":false},"
        "\"dirty_flag\":{\"version\":\"d1\",\"remote_version\":\"d1\",\"is_dirty\":true},"
        "\"behind_arr\":{\"version\":\"a1\",\"remote_version\":\"a1\","
        "\"commits_behind\":[\"x\",\"y\"]},"
        "\"detached\":{\"version\":\"d\",\"remote_version\":\"d\","
        "\"detached\":true,\"is_detached\":true},"
        "\"precedence\":{\"version\":\"p1\",\"remote_version\":\"p2\","
        "\"dirty\":true,\"invalid\":true},"
        "\"named\":{\"name\":\"custom\",\"version\":\"n\",\"remote_version\":\"n\"},"
        "\"empty\":{}"
        "}}}";
    ps_update_status updates;
    const ps_update_component *component;
    PS_CHECK(ps_parse_update_status(json, strlen(json), &updates) == PS_OK);
    PS_CHECK(updates.enabled && updates.available && !updates.truncated);
    PS_CHECK(updates.count == 12);
    component = find_component(&updates, "klipper");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_AVAILABLE);
    PS_CHECK(component != NULL && component->commits_behind == 3);
    component = find_component(&updates, "moonraker");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    component = find_component(&updates, "system");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_DIRTY);
    component = find_component(&updates, "invalid_one");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_INVALID);
    component = find_component(&updates, "corrupt_one");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_INVALID);
    component = find_component(&updates, "not_valid");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_INVALID);
    component = find_component(&updates, "dirty_flag");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_DIRTY);
    component = find_component(&updates, "behind_arr");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_AVAILABLE);
    PS_CHECK(component != NULL && component->commits_behind == 2);
    component = find_component(&updates, "detached");
    PS_CHECK(component != NULL && component->detached);
    PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    component = find_component(&updates, "precedence");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_INVALID);
    component = find_component(&updates, "custom");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    component = find_component(&updates, "empty");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    PS_CHECK(ps_updates_pending(&updates) == 8);
    PS_CHECK(strcmp(ps_update_state_name(PS_UPDATE_UNKNOWN), "unknown") == 0);
    PS_CHECK(ps_parse_update_status((char *)"{}", 2, &updates) == PS_ERR_UNSUPPORTED);
}

static void test_parse_mixed_status(void) {
    static char json[] =
        "{\"result\":{\"busy\":true,\"version_info\":{"
        "\"klipper\":{\"version\":\"v0.12.0-86-gabc123\","
        "\"remote_version\":\"v0.12.0-95-gdef456\",\"commits_behind\":[\"a\",\"b\",\"c\"]},"
        "\"moonraker\":{\"version\":\"v0.9.3\",\"remote_version\":\"v0.9.3\"},"
        "\"fluidd\":{\"version\":\"1.29.0\",\"remote_version\":\"1.30.0\"},"
        "\"mainsail\":{\"version\":\"2.13.0\",\"remote_version\":\"2.13.0\"},"
        "\"system\":{\"version\":\"2026.11.2\",\"remote_version\":\"2026.12.1\","
        "\"dirty\":true},"
        "\"very_long_component_name_that_exceeds_the_limit_xx\":{\"version\":\"x\"},"
        "\"long_version\":{"
        "\"version\":\"012345678901234567890123456789012345678901234567890123\","
        "\"remote_version\":\"short\"},"
        "\"no_remote\":{\"version\":\"local-only\"}"
        "}}}";
    static char empty[] = "{\"result\":{\"version_info\":{}}}";
    static char error_body[] =
        "{\"error\":{\"code\":400,\"message\":\"update manager unavailable\"}}";
    static char malformed[] = "{\"result\":{";
    ps_update_status updates;
    const ps_update_component *component;
    PS_CHECK(ps_parse_update_status(json, strlen(json), &updates) == PS_OK);
    PS_CHECK(updates.enabled && updates.available && updates.truncated && updates.busy);
    PS_CHECK(updates.count == 7);
    PS_CHECK(ps_updates_pending(&updates) == 4);
    component = find_component(&updates, "klipper");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_AVAILABLE);
    PS_CHECK(component != NULL && component->commits_behind == 3);
    PS_CHECK(strcmp(component->current, "v0.12.0-86-gabc123") == 0);
    PS_CHECK(strcmp(component->remote, "v0.12.0-95-gdef456") == 0);
    component = find_component(&updates, "moonraker");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    component = find_component(&updates, "fluidd");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_AVAILABLE);
    component = find_component(&updates, "mainsail");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    component = find_component(&updates, "system");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_DIRTY);
    component = find_component(&updates, "long_version");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_AVAILABLE);
    PS_CHECK(component != NULL && strlen(component->current) == PS_UPDATE_VERSION_MAX - 1);
    component = find_component(&updates, "no_remote");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    PS_CHECK(find_component(&updates, "very_long_component_name_that_exceeds_the_limit_xx") ==
             NULL);
    PS_CHECK(ps_parse_update_status(empty, strlen(empty), &updates) == PS_OK);
    PS_CHECK(updates.enabled && updates.available && updates.count == 0);
    PS_CHECK(ps_updates_pending(&updates) == 0);
    PS_CHECK(ps_parse_update_status(error_body, strlen(error_body), &updates) ==
             PS_ERR_UNSUPPORTED);
    PS_CHECK(ps_parse_update_status(malformed, strlen(malformed), &updates) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_update_status(NULL, 0, &updates) == PS_ERR_INVALID);
}

static void test_version_prefix_normalization(void) {
    static char json[] =
        "{\"result\":{\"version_info\":{"
        "\"fluidd\":{\"version\":\"v1.38.1\",\"remote_version\":\"1.38.1\"},"
        "\"remote_prefixed\":{\"version\":\"1.2.3\",\"remote_version\":\"V1.2.3\"},"
        "\"different\":{\"version\":\"v1.2.3\",\"remote_version\":\"1.2.4\"},"
        "\"older_rc\":{\"version\":\"1.2.3-rc10\",\"remote_version\":\"v1.2.3-rc2\"},"
        "\"newer_rc\":{\"version\":\"1.2.3-rc.2\",\"remote_version\":\"1.2.3-rc.10\"},"
        "\"stable_to_rc\":{\"version\":\"1.2.3\",\"remote_version\":\"1.2.3-rc1\"},"
        "\"rc_to_stable\":{\"version\":\"1.2.3-rc1\",\"remote_version\":\"1.2.3\"},"
        "\"older_build\":{\"version\":\"1.2.3.10\",\"remote_version\":\"1.2.3.2\"},"
        "\"newer_build\":{\"version\":\"1.2.3.2\",\"remote_version\":\"1.2.3.10\"},"
        "\"behind\":{\"version\":\"v1\",\"remote_version\":\"1\",\"commits_behind\":2},"
        "\"dirty\":{\"version\":\"v1\",\"remote_version\":\"1\",\"dirty\":true},"
        "\"no_remote\":{\"version\":\"v1\"}"
        "}}}";
    ps_update_status updates;
    const ps_update_component *component;
    PS_CHECK(ps_parse_update_status(json, strlen(json), &updates) == PS_OK);
    PS_CHECK(updates.count == 12);
    component = find_component(&updates, "fluidd");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    PS_CHECK(component != NULL && strcmp(component->current, "v1.38.1") == 0);
    PS_CHECK(component != NULL && strcmp(component->remote, "1.38.1") == 0);
    static const char *const current[] = {"remote_prefixed", "older_rc", "stable_to_rc",
                                          "older_build", "no_remote"};
    static const char *const newer[] = {"different", "behind", "newer_rc", "rc_to_stable",
                                        "newer_build"};
    for (size_t i = 0; i < sizeof(current) / sizeof(*current); i++) {
        component = find_component(&updates, current[i]);
        PS_CHECK(component != NULL && component->state == PS_UPDATE_UP_TO_DATE);
    }
    for (size_t i = 0; i < sizeof(newer) / sizeof(*newer); i++) {
        component = find_component(&updates, newer[i]);
        PS_CHECK(component != NULL && component->state == PS_UPDATE_AVAILABLE);
    }
    component = find_component(&updates, "dirty");
    PS_CHECK(component != NULL && component->state == PS_UPDATE_DIRTY);
    PS_CHECK(ps_updates_pending(&updates) == 6);
}

static void test_refresh_request_flag(void) {
    PS_CHECK(!ps_updates_take_refresh_request());
    ps_updates_request_refresh();
    ps_updates_request_refresh();
    PS_CHECK(ps_updates_take_refresh_request());
    PS_CHECK(!ps_updates_take_refresh_request());
}

static void test_parse_power_devices(void) {
    static char json[] =
        "{\"result\":{\"devices\":["
        "{\"device\":\"printer_psu\",\"status\":\"on\",\"locked_while_printing\":true},"
        "{\"device\":\"lights\",\"status\":\"off\"}]}}";
    ps_power_devices power;
    PS_CHECK(ps_parse_power_devices(json, strlen(json), &power) == PS_OK);
    PS_CHECK(power.enabled && power.available && !power.truncated);
    PS_CHECK(power.count == 2);
    PS_CHECK(strcmp(power.devices[0].device, "printer_psu") == 0);
    PS_CHECK(power.devices[0].on && power.devices[0].locked_while_printing);
    PS_CHECK(strcmp(power.devices[1].device, "lights") == 0);
    PS_CHECK(!power.devices[1].on);
    PS_CHECK(ps_parse_power_devices((char *)"{}", 2, &power) == PS_ERR_UNSUPPORTED);
}

static int make_http_response(char *buffer, size_t capacity, int status_code, const char *body,
                              size_t body_length) {
    return snprintf(buffer, capacity,
                    "HTTP/1.1 %d Test\r\nContent-Type: application/json\r\n"
                    "Content-Length: %zu\r\n\r\n%s",
                    status_code, body_length, body);
}

static void test_fetch_loopback(void) {
    static const char *STATUS_BODY =
        "{\"result\":{\"version_info\":{"
        "\"klipper\":{\"version\":\"v1\",\"remote_version\":\"v2\",\"commits_behind\":1},"
        "\"moonraker\":{\"version\":\"m1\",\"remote_version\":\"m1\"}}}}";
    static const char *POWER_BODY =
        "{\"result\":{\"devices\":[{\"device\":\"psu\",\"status\":\"on\"}]}}";
    static const char *NOT_FOUND = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    static const char *FORBIDDEN = "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n";
    char response[1024];
    char base[64];
    int length;
    ps_mock_server server;
    ps_updates_fetcher fetcher;
    ps_update_status updates;
    ps_power_devices power;
    length = make_http_response(response, sizeof(response), 200, STATUS_BODY, strlen(STATUS_BODY));
    PS_CHECK(length > 0 && (size_t)length < sizeof(response));
    PS_CHECK(ps_mock_start(&server, response, (size_t)length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_updates_fetcher_init(&fetcher);
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, base, "token", NULL) == PS_OK);
    PS_CHECK(ps_updates_fetch_status(&fetcher, &updates) == PS_OK);
    PS_CHECK(updates.count == 2);
    PS_CHECK(ps_updates_pending(&updates) == 1);
    ps_mock_stop(&server);

    length = make_http_response(response, sizeof(response), 200, POWER_BODY, strlen(POWER_BODY));
    PS_CHECK(length > 0 && (size_t)length < sizeof(response));
    PS_CHECK(ps_mock_start(&server, response, (size_t)length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_updates_fetch_power(&fetcher, &power) == PS_OK);
    PS_CHECK(power.count == 1 && power.devices[0].on);
    ps_mock_stop(&server);

    PS_CHECK(ps_mock_start(&server, NOT_FOUND, strlen(NOT_FOUND), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_updates_fetch_status(&fetcher, &updates) == PS_ERR_UNSUPPORTED);
    ps_mock_stop(&server);

    PS_CHECK(ps_mock_start(&server, FORBIDDEN, strlen(FORBIDDEN), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_updates_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_updates_fetch_power(&fetcher, &power) == PS_ERR_AUTH);
    ps_mock_stop(&server);
}

int main(void) {
    test_configure_token_validation();
    test_parse_component_states();
    test_parse_mixed_status();
    test_version_prefix_normalization();
    test_refresh_request_flag();
    test_parse_power_devices();
    test_fetch_loopback();
    return ps_test_report("updates_net");
}
