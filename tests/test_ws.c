#include "test_ws_internal.h"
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

void test_handshake_request_bounds(void);

static void test_discovery_and_merge(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    int connections;
    int commands;
    int round;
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
    PS_CHECK(session.snapshot.estimated_total_s == 400);
    PS_CHECK(session.snapshot.file_position == 123);
    PS_CHECK(session.snapshot.sequence >= 2);
    PS_CHECK(session.status.eventtime_s > 1234.0);
    ps_session_shutdown(&session);
    PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(session.status.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(!session.started);
    PS_CHECK(!session.status.connected);
    PS_CHECK(session.ws.fd == -1);
    PS_CHECK(!ps_ws_is_open(&session.ws));
    PS_CHECK(!ps_ws_tx_pending(&session.ws));
    PS_CHECK(session.ws.request_len == 0 && session.ws.tx_len == 0);
    PS_CHECK(session.next_action_ms == INT64_MAX);
    connections = atomic_load(&mock.connections);
    commands = atomic_load(&mock.commands);
    for (round = 1; round <= 5; round++) {
        ps_session_step(&session, ps_now_ms() + (int64_t)round * 3000);
        PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
        PS_CHECK(session.status.state == PS_SESSION_DISCONNECTED);
        PS_CHECK(!session.started);
        PS_CHECK(!session.status.connected);
        PS_CHECK(session.ws.fd == -1);
        PS_CHECK(!ps_ws_is_open(&session.ws));
        PS_CHECK(!ps_ws_tx_pending(&session.ws));
        PS_CHECK(session.ws.request_len == 0 && session.ws.tx_len == 0);
        PS_CHECK(session.next_action_ms == INT64_MAX);
    }
    PS_CHECK(atomic_load(&mock.connections) == connections);
    PS_CHECK(atomic_load(&mock.commands) == commands);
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

static void test_console_cap(void) {
    ps_session session;
    char line[PS_SESSION_CONSOLE_WIDTH + 1];
    const size_t prefix = PS_SESSION_CONSOLE_WIDTH - sizeof("...");
    ps_session_init(&session);
    memset(line, 'x', sizeof(line));
    line[sizeof(line) - 2] = '\0';
    ps_session_console_push(&session, line);
    PS_CHECK(strcmp(session.console[0], line) == 0);

    line[sizeof(line) - 2] = 'x';
    line[sizeof(line) - 1] = '\0';
    ps_session_console_push(&session, line);
    PS_CHECK(memcmp(session.console[1], line, prefix) == 0);
    PS_CHECK(strcmp(session.console[1] + prefix, "...") == 0);

    memcpy(line + prefix - 1, "\xc2\xb0", 2);
    ps_session_console_push(&session, line);
    PS_CHECK(memcmp(session.console[2], line, prefix - 1) == 0);
    PS_CHECK(strcmp(session.console[2] + prefix - 1, "...") == 0);

    ps_session_console_push(&session, "time\r\n");
    PS_CHECK(strcmp(session.console[3], "time") == 0);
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

    config = base_config();
    config.partial_status = NULL;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    session.ping_interval_ms = 30;
    session.pong_timeout_ms = 200;
    PS_CHECK(wait_live(&session, 3000));
    start = ps_now_ms();
    while (ps_now_ms() - start < 1500 &&
           !(atomic_load(&mock.pings) > 0 && session.status.last_rtt_ms > 0)) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(atomic_load(&mock.pings) > 0);
    PS_CHECK(session.state == PS_SESSION_LIVE);
    PS_CHECK(session.status.last_rtt_ms > 0);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);

    config = base_config();
    config.partial_status = NULL;
    config.withhold_pong = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    session.ping_interval_ms = 30;
    session.pong_timeout_ms = 80;
    PS_CHECK(wait_live(&session, 3000));
    start = ps_now_ms();
    while (ps_now_ms() - start < 1500 && session.state == PS_SESSION_LIVE) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(atomic_load(&mock.pings) > 0);
    PS_CHECK(session.state != PS_SESSION_LIVE);
    PS_CHECK(strstr(session.status.error, "pong timeout") != NULL);
    PS_CHECK(session.status.reconnect_count > 0);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_zeroed_ws_destroy_preserves_stdin(void) {
    int before = fcntl(STDIN_FILENO, F_GETFD);
    ps_ws ws;
    memset(&ws, 0, sizeof(ws));
    PS_CHECK(!ps_ws_is_open(&ws));
    ps_ws_destroy(&ws);
    PS_CHECK(fcntl(STDIN_FILENO, F_GETFD) == before);
    PS_CHECK(ws.fd == -1);
    PS_CHECK(ws.state == PS_WS_CLOSED);
}

static void test_close_is_nonblocking_under_pressure(void) {
    int sockets[2];
    int flags;
    int size = 4096;
    char fill[1024];
    int64_t start;
    int64_t elapsed;
    ps_session session;
    PS_CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    flags = fcntl(sockets[0], F_GETFL, 0);
    PS_CHECK(flags >= 0);
    PS_CHECK(fcntl(sockets[0], F_SETFL, flags | O_NONBLOCK) == 0);
    (void)setsockopt(sockets[0], SOL_SOCKET, SO_SNDBUF, &size, sizeof(size));
    memset(fill, 'f', sizeof(fill));
    while (send(sockets[0], fill, sizeof(fill), MSG_DONTWAIT) > 0) {
    }
    ps_session_init(&session);
    session.started = true;
    session.ws.fd = sockets[0];
    session.ws.state = PS_WS_OPEN;
    start = ps_now_ms();
    ps_session_shutdown(&session);
    elapsed = ps_now_ms() - start;
    PS_CHECK(elapsed >= 0 && elapsed < 100);
    PS_CHECK(session.ws.fd == -1);
    close(sockets[1]);
}

int main(void) {
    load_fixtures();
    test_zeroed_ws_destroy_preserves_stdin();
    test_close_is_nonblocking_under_pressure();
    test_handshake_request_bounds();
    test_tls_websocket_rejected();
    test_init_resets_metadata_only();
    test_accept_key();
    test_secure_handshake_keys();
    test_send_timeout_errors();
    test_discovery_and_merge();
    test_console_seed();
    test_console_cap();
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
