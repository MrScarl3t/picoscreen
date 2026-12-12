#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "core/ps_time.h"
#include "net/ps_session.h"
#include "net/ps_ws.h"
#include "ps_test_util.h"
#include "ps_ws_mock.h"

static char SERVER_INFO[4096];
static char PRINTER_INFO[4096];
static char OBJECTS_LIST[4096];

static const char *INITIAL_STATUS =
    "{\"print_stats\":{\"state\":\"printing\",\"filename\":\"benchy.gcode\","
    "\"print_duration\":100.0,\"total_duration\":200.0,\"message\":\"\"},"
    "\"heater_bed\":{\"temperature\":60.2,\"target\":60.0},"
    "\"extruder\":{\"temperature\":210.5,\"target\":210.0},"
    "\"chamber\":{\"temperature\":35.0,\"target\":0.0},"
    "\"display_status\":{\"progress\":0.25,\"message\":\"Printing\"},"
    "\"virtual_sdcard\":{\"progress\":0.25,\"file_position\":123},"
    "\"gcode_move\":{\"speed_factor\":1.0,\"flow_factor\":1.0},"
    "\"webhooks\":{\"state\":\"ready\"}}";

static const char *PARTIAL_STATUS =
    "{\"extruder\":{\"temperature\":215.5},\"print_stats\":{\"state\":\"printing\"}}";

static void sleep_us(long microseconds) {
    struct timespec request;
    request.tv_sec = microseconds / 1000000L;
    request.tv_nsec = (microseconds % 1000000L) * 1000L;
    nanosleep(&request, NULL);
}

static void load_fixtures(void) {
    size_t length;
    (void)ps_fixture_read("server_info.json", SERVER_INFO, sizeof(SERVER_INFO), &length);
    (void)ps_fixture_read("printer_info.json", PRINTER_INFO, sizeof(PRINTER_INFO), &length);
    (void)ps_fixture_read("objects_list.json", OBJECTS_LIST, sizeof(OBJECTS_LIST), &length);
}

static ps_ws_mock_config base_config(void) {
    ps_ws_mock_config config;
    memset(&config, 0, sizeof(config));
    config.server_info = SERVER_INFO;
    config.printer_info = PRINTER_INFO;
    config.objects_list = OBJECTS_LIST;
    config.initial_status = INITIAL_STATUS;
    config.partial_status = PARTIAL_STATUS;
    return config;
}

static ps_http_timeouts fast_timeouts(void) {
    ps_http_timeouts timeouts;
    timeouts.connect_ms = 500;
    timeouts.write_ms = 500;
    timeouts.read_ms = 1000;
    timeouts.total_ms = 2000;
    return timeouts;
}

static void session_setup(ps_session *session, const ps_ws_mock *mock) {
    char url[128];
    ps_http_timeouts timeouts = fast_timeouts();
    ps_ws_mock_url(mock, url, sizeof(url));
    ps_session_init(session);
    PS_CHECK(ps_session_configure(session, url, NULL, &timeouts) == PS_OK);
    ps_session_start(session, ps_now_ms());
}

static bool wait_live(ps_session *session, int timeout_ms) {
    int64_t start = ps_now_ms();
    while (ps_now_ms() - start < timeout_ms) {
        ps_session_step(session, ps_now_ms());
        if (session->state == PS_SESSION_LIVE) {
            return true;
        }
        sleep_us(2000);
    }
    return false;
}

static void test_discovery_and_merge(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    PS_CHECK(session.status.connected);
    PS_CHECK(session.capabilities.object_count >= 10);
    PS_CHECK((session.capabilities.flags & PS_CAP_EXTRUDER) != 0);
    PS_CHECK((session.capabilities.flags & PS_CAP_HEATER_BED) != 0);
    PS_CHECK((session.capabilities.flags & PS_CAP_CHAMBER) != 0);
    PS_CHECK(session.snapshot.hotend.present);
    PS_CHECK(session.snapshot.hotend.current_c > 209.0f &&
             session.snapshot.hotend.current_c < 216.0f);
    PS_CHECK(session.snapshot.bed.current_c > 59.0f && session.snapshot.bed.current_c < 61.0f);
    PS_CHECK(session.snapshot.chamber.current_c > 34.0f);
    PS_CHECK(session.snapshot.progress > 0.24f && session.snapshot.progress < 0.26f);
    PS_CHECK(strcmp(session.snapshot.filename, "benchy.gcode") == 0);
    start = ps_now_ms();
    while (ps_now_ms() - start < 1000 && session.snapshot.hotend.current_c < 215.0f) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.snapshot.hotend.current_c > 215.0f);
    PS_CHECK(session.snapshot.hotend.target_c > 209.0f &&
             session.snapshot.hotend.target_c < 211.0f);
    PS_CHECK(strcmp(session.snapshot.filename, "benchy.gcode") == 0);
    PS_CHECK(session.snapshot.print_duration_s == 100);
    PS_CHECK(session.snapshot.estimated_total_s == 200);
    PS_CHECK(session.snapshot.file_position == 123);
    PS_CHECK(session.snapshot.sequence >= 2);
    PS_CHECK(session.status.eventtime_s > 1234.0);
    ps_session_shutdown(&session);
    ps_session_step(&session, ps_now_ms() + 3000);
    PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
    ps_ws_mock_stop(&mock);
}

static void test_fragmented_message(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    config.send_fragmented = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    start = ps_now_ms();
    while (ps_now_ms() - start < 1000 && session.snapshot.hotend.current_c < 215.0f) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.state == PS_SESSION_LIVE);
    PS_CHECK(session.snapshot.hotend.current_c > 215.0f);
    PS_CHECK(session.status.protocol_errors == 0);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_ping_keepalive(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    config.partial_status = NULL;
    config.send_ping = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    session.ping_interval_ms = 30;
    session.pong_timeout_ms = 150;
    PS_CHECK(wait_live(&session, 3000));
    start = ps_now_ms();
    while (ps_now_ms() - start < 400) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.state == PS_SESSION_LIVE);
    PS_CHECK(atomic_load(&mock.pongs) > 0);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_reconnect_and_resubscribe(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    config.disconnect_after_subscribe = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    start = ps_now_ms();
    while (ps_now_ms() - start < 4000 &&
           (session.state != PS_SESSION_LIVE || session.status.reconnect_count == 0 ||
            atomic_load(&mock.connections) < 2)) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.status.reconnect_count >= 1);
    PS_CHECK(atomic_load(&mock.connections) >= 2);
    PS_CHECK(session.state == PS_SESSION_LIVE);
    PS_CHECK(session.status.connected);
    PS_CHECK((session.capabilities.flags & PS_CAP_EXTRUDER) != 0);
    PS_CHECK(session.snapshot.sequence >= 2);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_malformed_frames(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    config.send_malformed = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    start = ps_now_ms();
    while (ps_now_ms() - start < 2500 && session.state != PS_SESSION_BACKOFF) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.state == PS_SESSION_BACKOFF);
    PS_CHECK(session.status.error[0] != '\0');
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);

    config = base_config();
    config.send_oversized = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    start = ps_now_ms();
    while (ps_now_ms() - start < 2500 && session.state != PS_SESSION_BACKOFF) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.state == PS_SESSION_BACKOFF);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_invalid_json_survives(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    config.send_invalid_json = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    start = ps_now_ms();
    while (ps_now_ms() - start < 1000 && session.snapshot.hotend.current_c < 215.0f) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.state == PS_SESSION_LIVE);
    PS_CHECK(session.status.protocol_errors >= 1);
    PS_CHECK(session.snapshot.hotend.current_c > 215.0f);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_stale_snapshot(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    config.partial_status = NULL;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    session.stale_ms = 100;
    sleep_us(160000);
    ps_session_step(&session, ps_now_ms());
    PS_CHECK(session.status.stale);
    PS_CHECK(ps_session_is_stale(&session, ps_now_ms()));
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_accept_key(void) {
    char accept[PS_WS_ACCEPT_MAX];
    PS_CHECK(ps_ws_accept_key("dGhlIHNhbXBsZSBub25jZQ==", accept, sizeof(accept)) == PS_OK);
    PS_CHECK(strcmp(accept, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") == 0);
}

int main(void) {
    load_fixtures();
    test_accept_key();
    test_discovery_and_merge();
    test_fragmented_message();
    test_ping_keepalive();
    test_reconnect_and_resubscribe();
    test_malformed_frames();
    test_invalid_json_survives();
    test_stale_snapshot();
    return ps_test_report("ws");
}
