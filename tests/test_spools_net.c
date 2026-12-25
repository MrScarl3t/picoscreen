/*
 * Purpose: Offline tests for Spoolman token validation, parsers, and fetchers.
 * Ownership: Each test owns its fetcher, models, and loopback mock server.
 * Threading: Test thread plus ps_mock_server's local listener thread.
 * Lifetime: Mock and responses are stack values stopped before return.
 * Related: net/ps_spools_net.h, tests/ps_test_util.h.
 */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "net/ps_spools_net.h"
#include "ps_test_util.h"

static void test_configure_token_validation(void) {
    ps_spools_fetcher fetcher;
    char long_token[PS_HTTP_MAX_TOKEN + 1];
    ps_spools_fetcher_init(&fetcher);
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "http://127.0.0.1:1", "valid-token", NULL) ==
             PS_OK);
    PS_CHECK(strcmp(fetcher.token, "valid-token") == 0);
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\r\nX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(strcmp(fetcher.token, "valid-token") == 0);
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\nX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\rX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "http://127.0.0.1:1", NULL, NULL) == PS_OK);
    PS_CHECK(fetcher.token[0] == '\0');
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "http://127.0.0.1:1", "", NULL) == PS_OK);
    PS_CHECK(fetcher.token[0] == '\0');
    memset(long_token, 'a', sizeof(long_token));
    long_token[PS_HTTP_MAX_TOKEN] = '\0';
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "http://127.0.0.1:1", long_token, NULL) ==
             PS_ERR_INVALID);
    long_token[PS_HTTP_MAX_TOKEN - 1] = '\0';
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "http://127.0.0.1:1", long_token, NULL) ==
             PS_OK);
    PS_CHECK(strlen(fetcher.token) == PS_HTTP_MAX_TOKEN - 1);
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, "not-a-url", "token", NULL) ==
             PS_ERR_UNSUPPORTED);
}

static void test_parse_status_and_id(void) {
    static char status[] =
        "{\"result\":{\"enabled\":true,\"spoolman_connected\":true,\"active_spool_id\":2,"
        "\"spools\":[{\"id\":1,\"name\":\"PLA Red\",\"material\":\"PLA\","
        "\"color_hex\":\"#FF0000\",\"remaining_weight\":750.5,\"remaining_pct\":75.5},"
        "{\"id\":2,\"name\":\"PETG Blue\",\"material\":\"PETG\",\"color\":\"0000FF\","
        "\"remaining_weight\":1000,\"remaining_pct\":50}],"
        "\"lane_status\":[{\"index\":0,\"spool_id\":2,\"material\":\"PETG\","
        "\"color_hex\":\"0000FF\",\"remaining_pct\":50}]}}";
    static char disabled[] = "{\"result\":{\"enabled\":false}}";
    static char malformed[] = "{\"result\":{\"spools\":\"bad\"}}";
    static char spool_id[] = "{\"result\":{\"spool_id\":2}}";
    static char id_alias[] = "{\"result\":{\"id\":1}}";
    ps_spools spools;
    PS_CHECK(ps_parse_spoolman_status(status, strlen(status), &spools) == PS_OK);
    PS_CHECK(spools.enabled && spools.available);
    PS_CHECK(spools.spool_count == 2);
    PS_CHECK(spools.active_id == 2);
    PS_CHECK(spools.spools[0].id == 1);
    PS_CHECK(strcmp(spools.spools[0].name, "PLA Red") == 0);
    PS_CHECK(strcmp(spools.spools[0].material, "PLA") == 0);
    PS_CHECK(spools.spools[0].color_rgb == 0xFF0000u);
    PS_CHECK(spools.spools[0].remaining_g > 750.4f && spools.spools[0].remaining_g < 750.6f);
    PS_CHECK(spools.spools[0].remaining_pct > 75.4f && spools.spools[0].remaining_pct < 75.6f);
    PS_CHECK(!spools.spools[0].active);
    PS_CHECK(spools.spools[1].active);
    PS_CHECK(spools.lane_count == 1);
    PS_CHECK(spools.lanes[0].present && spools.lanes[0].spool_id == 2);
    PS_CHECK(strcmp(spools.lanes[0].material, "PETG") == 0);
    PS_CHECK(ps_parse_spoolman_spool_id(spool_id, strlen(spool_id), &spools) == PS_OK);
    PS_CHECK(spools.active_id == 2);
    PS_CHECK(ps_parse_spoolman_spool_id(id_alias, strlen(id_alias), &spools) == PS_OK);
    PS_CHECK(spools.active_id == 1);
    PS_CHECK(spools.spools[0].active && !spools.spools[1].active);
    PS_CHECK(ps_parse_spoolman_status(disabled, strlen(disabled), &spools) == PS_ERR_UNSUPPORTED);
    PS_CHECK(!spools.enabled && !spools.available);
    PS_CHECK(ps_parse_spoolman_status(malformed, strlen(malformed), &spools) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_spoolman_status((char *)"{", 1, &spools) != PS_OK);
    PS_CHECK(ps_parse_spoolman_spool_id(malformed, strlen(malformed), &spools) == PS_ERR_PROTOCOL);
    char null_id[] = "{\"result\":{\"spool_id\":null}}";
    char zero_id[] = "{\"result\":{\"id\":0}}";
    char bad_id[] = "{\"result\":{\"spool_id\":\"bad\"}}";
    PS_CHECK(ps_parse_spoolman_spool_id(null_id, strlen(null_id), &spools) == PS_OK);
    PS_CHECK(spools.active_id == 0);
    PS_CHECK(ps_parse_spoolman_spool_id(zero_id, strlen(zero_id), &spools) == PS_OK);
    PS_CHECK(spools.active_id == 0);
    PS_CHECK(ps_parse_spoolman_spool_id(bad_id, strlen(bad_id), &spools) == PS_ERR_PROTOCOL);
    {
        char huge[] = "{\"result\":{\"enabled\":true,\"spools\":[{\"id\":1,"
                      "\"remaining_weight\":1e300,\"initial_weight\":1e300},"
                      "{\"id\":2,\"remaining_weight\":-1e300},"
                      "{\"id\":3,\"remaining_weight\":3.4028234663852886e38}],"
                      "\"lane_status\":[{\"index\":300,\"spool_id\":3000000000}]}}";
        PS_CHECK(ps_parse_spoolman_status(huge, strlen(huge), &spools) == PS_OK);
        PS_CHECK(spools.spool_count == 3);
        PS_CHECK(isfinite(spools.spools[0].remaining_g) && spools.spools[0].remaining_g == FLT_MAX);
        PS_CHECK(isfinite(spools.spools[1].remaining_g) && spools.spools[1].remaining_g == 0.0f);
        PS_CHECK(isfinite(spools.spools[2].remaining_g) && spools.spools[2].remaining_g == FLT_MAX);
        PS_CHECK(spools.lane_count == 1);
        PS_CHECK(spools.lanes[0].index == UINT8_MAX);
        PS_CHECK(spools.lanes[0].spool_id == INT32_MAX);
    }
}

static void test_parse_real_status_and_spool_list(void) {
    static char real_status[] =
        "{\"result\":{\"spoolman_connected\":true,\"pending_reports\":[],\"spool_id\":null}}";
    static char disconnected[] = "{\"result\":{\"spoolman_connected\":false}}";
    static char list_wrapped[] =
        "{\"result\":[{\"id\":7,\"filament\":{\"name\":\"Galaxy Black\","
        "\"vendor\":{\"name\":\"Prusament\"},\"material\":\"PETG\","
        "\"color_hex\":\"112233\",\"weight\":1000},\"remaining_weight\":250,"
        "\"initial_weight\":1000},{\"id\":8,\"name\":\"Partner\","
        "\"used_weight\":100,\"initial_weight\":500},{\"id\":0,\"name\":\"bad\"},"
        "{\"id\":9}]}";
    static char list_bare[] =
        "[{\"id\":3,\"name\":\"White\",\"material\":\"PLA\",\"color_hex\":\"#FFFFFF\","
        "\"remaining_weight\":800,\"remaining_pct\":80}]";
    static char list_empty[] = "{\"result\":[]}";
    static char list_obj[] =
        "{\"result\":{\"active_spool_id\":4,\"spools\":[{\"id\":4,\"name\":\"ASA\","
        "\"filament\":{\"material\":\"ASA\"}}]}}";
    static char list_bad_shape[] = "{\"result\":{}}";
    ps_spools spools;
    PS_CHECK(ps_parse_spoolman_status(real_status, strlen(real_status), &spools) == PS_OK);
    PS_CHECK(spools.enabled && spools.available);
    PS_CHECK(spools.spool_count == 0 && spools.active_id == 0);
    PS_CHECK(ps_parse_spoolman_status(disconnected, strlen(disconnected), &spools) ==
             PS_ERR_UNSUPPORTED);
    PS_CHECK(!spools.enabled && !spools.available);
    PS_CHECK(ps_parse_spoolman_spools(list_wrapped, strlen(list_wrapped), &spools) == PS_OK);
    PS_CHECK(spools.enabled && spools.available && spools.spool_count == 3);
    PS_CHECK(spools.spools[0].id == 7);
    PS_CHECK(strcmp(spools.spools[0].name, "Prusament Galaxy Black") == 0);
    PS_CHECK(strcmp(spools.spools[0].material, "PETG") == 0);
    PS_CHECK(spools.spools[0].color_rgb == 0x112233u);
    PS_CHECK(spools.spools[0].remaining_g > 249.9f && spools.spools[0].remaining_g < 250.1f);
    PS_CHECK(spools.spools[0].remaining_pct > 24.9f && spools.spools[0].remaining_pct < 25.1f);
    PS_CHECK(spools.spools[1].id == 8 && strcmp(spools.spools[1].name, "Partner") == 0);
    PS_CHECK(spools.spools[1].remaining_g > 399.9f && spools.spools[1].remaining_g < 400.1f);
    PS_CHECK(spools.spools[1].remaining_pct > 79.9f && spools.spools[1].remaining_pct < 80.1f);
    PS_CHECK(spools.spools[2].id == 9 && strcmp(spools.spools[2].name, "Spool") == 0);
    PS_CHECK(spools.spools[2].remaining_g == 0.0f && spools.spools[2].remaining_pct == 0.0f);
    PS_CHECK(ps_parse_spoolman_spools(list_bare, strlen(list_bare), &spools) == PS_OK);
    PS_CHECK(spools.spool_count == 1 && spools.spools[0].id == 3);
    PS_CHECK(spools.spools[0].color_rgb == 0xFFFFFFu);
    PS_CHECK(spools.spools[0].remaining_pct > 79.9f && spools.spools[0].remaining_pct < 80.1f);
    PS_CHECK(ps_parse_spoolman_spools(list_obj, strlen(list_obj), &spools) == PS_OK);
    PS_CHECK(spools.spool_count == 1 && spools.active_id == 4 && spools.spools[0].active);
    PS_CHECK(ps_parse_spoolman_spools(list_empty, strlen(list_empty), &spools) == PS_OK);
    PS_CHECK(spools.spool_count == 0 && spools.enabled && spools.available);
    PS_CHECK(ps_parse_spoolman_spools(list_bad_shape, strlen(list_bad_shape), &spools) ==
             PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_spoolman_spools((char *)"{", 1, &spools) != PS_OK);
    PS_CHECK(ps_parse_spoolman_spools((char *)"[]", 2, &spools) == PS_OK);
    PS_CHECK(spools.spool_count == 0);
}

static int make_http_response(char *buffer, size_t capacity, int status_code, const char *body,
                              size_t body_length) {
    return snprintf(buffer, capacity,
                    "HTTP/1.1 %d Test\r\nContent-Type: application/json\r\n"
                    "Content-Length: %zu\r\n\r\n%s",
                    status_code, body_length, body);
}

static void test_fetch_loopback(void) {
    static const char *BODY =
        "{\"result\":{\"enabled\":true,\"spoolman_connected\":true,\"active_spool_id\":1,"
        "\"spools\":[{\"id\":1,\"name\":\"PLA\",\"material\":\"PLA\","
        "\"color_hex\":\"00FF00\",\"remaining_weight\":500,\"remaining_pct\":50}]}}";
    static const char *ID_BODY = "{\"result\":{\"spool_id\":1}}";
    static const char *NOT_FOUND = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    static const char *UNAUTHORIZED = "HTTP/1.1 401 Unauthorized\r\nContent-Length: 0\r\n\r\n";
    char response[1024];
    char base[64];
    int length;
    ps_mock_server server;
    ps_spools_fetcher fetcher;
    ps_spools spools;
    length = make_http_response(response, sizeof(response), 200, BODY, strlen(BODY));
    PS_CHECK(length > 0 && (size_t)length < sizeof(response));
    PS_CHECK(ps_mock_start(&server, response, (size_t)length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_spools_fetcher_init(&fetcher);
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, base, "token", NULL) == PS_OK);
    PS_CHECK(ps_spools_fetch_status(&fetcher, &spools) == PS_OK);
    PS_CHECK(spools.spool_count == 1 && spools.active_id == 1);
    ps_mock_stop(&server);

    length = make_http_response(response, sizeof(response), 200, ID_BODY, strlen(ID_BODY));
    PS_CHECK(length > 0 && (size_t)length < sizeof(response));
    PS_CHECK(ps_mock_start(&server, response, (size_t)length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_spools_fetch_spool_id(&fetcher, &spools) == PS_OK);
    PS_CHECK(spools.active_id == 1);
    ps_mock_stop(&server);

    PS_CHECK(ps_mock_start(&server, NOT_FOUND, strlen(NOT_FOUND), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_spools_fetch_status(&fetcher, &spools) == PS_ERR_UNSUPPORTED);
    ps_mock_stop(&server);

    PS_CHECK(ps_mock_start(&server, UNAUTHORIZED, strlen(UNAUTHORIZED), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_spools_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_spools_fetch_spool_id(&fetcher, &spools) == PS_ERR_AUTH);
    ps_mock_stop(&server);
}

int main(void) {
    test_configure_token_validation();
    test_parse_status_and_id();
    test_parse_real_status_and_spool_list();
    test_fetch_loopback();
    return ps_test_report("spools_net");
}
