#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "core/ps_intent.h"
#include "core/ps_time.h"
#include "net/ps_session.h"
#include "net/ps_ws.h"
#include "net/ps_ws_internal.h"
#include "ps_test_util.h"
#include "ps_ws_mock.h"

#include "ps_ws_test_support.h"
#include "test_ws_protocol.h"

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

static void test_console_seed(void) {
    static const char store[] =
        "{\"result\":{\"responses\":[{\"message\":\"oldest\"},null,\"newer\"]}}";
    static const char alternate[] = "{\"result\":{\"gcode_store\":[{\"message\":\"latest\"}]}}";
    ps_session session;
    ps_session_init(&session);
    ps_session_seed_gcode_store(&session, store, sizeof(store) - 1);
    ps_session_seed_gcode_store(&session, alternate, sizeof(alternate) - 1);
    ps_session_seed_gcode_store(&session, "[", 1);
    PS_CHECK(session.console_count == 3);
    PS_CHECK(strcmp(session.console[0], "oldest") == 0);
    PS_CHECK(strcmp(session.console[1], "newer") == 0);
    PS_CHECK(strcmp(session.console[2], "latest") == 0);
}

static void test_kalico_host_sensor(void) {
    static const char *OBJECTS = "{\"result\":{\"objects\":[\"temperature_host mainboard\"]}}";
    static const char *STATUS = "{\"temperature_host mainboard\":{\"temperature\":35.71},"
                                "\"temperature_host_extra\":{\"temperature\":40.0},"
                                "\"webhooks\":{\"state\":\"ready\"}}";
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    config.objects_list = OBJECTS;
    config.initial_status = STATUS;
    config.partial_status = NULL;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    PS_CHECK(session.snapshot.host_temp.present);
    PS_CHECK(session.snapshot.host_temp.current_c > 35.70f &&
             session.snapshot.host_temp.current_c < 35.72f);
    PS_CHECK((session.capabilities.flags & PS_CAP_TEMP_SENSOR) != 0);
    ps_session_shutdown(&session);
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

static void test_auto_reconnect_disabled_and_manual(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    int64_t now;
    config.disconnect_after_subscribe = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(session.auto_reconnect);
    ps_session_set_auto_reconnect(&session, false);
    PS_CHECK(!session.auto_reconnect);
    start = ps_now_ms();
    while (ps_now_ms() - start < 3000 && session.status.reconnect_count == 0) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.status.reconnect_count == 1);
    PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(!session.status.connected);
    PS_CHECK(!session.status.stale);
    PS_CHECK(!session.status.klippy_ready);
    PS_CHECK(session.next_action_ms == INT64_MAX);
    PS_CHECK(session.status.backoff_ms == 0);
    ps_session_step(&session, ps_now_ms() + 10000);
    PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(atomic_load(&mock.connections) == 1);
    now = ps_now_ms();
    ps_session_reconnect(&session, now);
    PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(session.next_action_ms == now);
    PS_CHECK(session.backoff_ms == PS_SESSION_BACKOFF_MIN_MS);
    PS_CHECK(session.status.backoff_ms == 0);
    PS_CHECK(wait_live(&session, 3000));
    PS_CHECK(atomic_load(&mock.connections) >= 2);
    now = ps_now_ms();
    ps_session_reconnect(&session, now);
    PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(session.next_action_ms == now);
    PS_CHECK(wait_live(&session, 3000));
    PS_CHECK(atomic_load(&mock.connections) >= 3);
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

int main(void) {
    load_fixtures();
    test_tls_websocket_rejected();
    test_init_resets_metadata_only();
    test_accept_key();
    test_secure_handshake_keys();
    test_send_timeout_errors();
    test_discovery_and_merge();
    test_console_seed();
    test_kalico_host_sensor();
    test_fragmented_message();
    test_ping_keepalive();
    test_reconnect_and_resubscribe();
    test_auto_reconnect_disabled_and_manual();
    test_malformed_frames();
    test_invalid_json_survives();
    test_stale_snapshot();
    return ps_test_report("ws");
}
