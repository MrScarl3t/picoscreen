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

static void test_accept_key(void) {
    char accept[PS_WS_ACCEPT_MAX];
    PS_CHECK(ps_ws_accept_key("dGhlIHNhbXBsZSBub25jZQ==", accept, sizeof(accept)) == PS_OK);
    PS_CHECK(strcmp(accept, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") == 0);
}

static void test_secure_handshake_keys(void) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    char base[64];
    char first[sizeof(((ps_ws *)0)->key)];
    ps_http_timeouts timeouts = fast_timeouts();
    ps_url url;
    ps_ws ws;
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    PS_CHECK(listener >= 0);
    if (listener < 0) {
        return;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    PS_CHECK(bind(listener, (struct sockaddr *)&address, sizeof(address)) == 0);
    PS_CHECK(listen(listener, 4) == 0);
    PS_CHECK(getsockname(listener, (struct sockaddr *)&address, &address_length) == 0);
    snprintf(base, sizeof(base), "http://127.0.0.1:%u", (unsigned)ntohs(address.sin_port));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    ps_ws_init(&ws);
    PS_CHECK(ps_ws_open_start(&ws, &url, "/websocket", NULL, &timeouts, ps_now_ms()) == PS_OK);
    PS_CHECK(strlen(ws.key) > 0);
    memcpy(first, ws.key, sizeof(first));
    PS_CHECK(ps_ws_open_start(&ws, &url, "/websocket", NULL, &timeouts, ps_now_ms()) == PS_OK);
    PS_CHECK(strcmp(first, ws.key) != 0);
    ps_ws_destroy(&ws);
    close(listener);
}

static void open_full_ws(ps_ws *ws, int fds[2]) {
    uint8_t fill[1024];
    int flags;
    int size = 4096;
    memset(fill, 'f', sizeof(fill));
    PS_CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
    flags = fcntl(fds[0], F_GETFL, 0);
    PS_CHECK(flags >= 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, flags | O_NONBLOCK) == 0);
    (void)setsockopt(fds[0], SOL_SOCKET, SO_SNDBUF, &size, sizeof(size));
    ps_ws_init(ws);
    ws->fd = fds[0];
    ws->state = PS_WS_OPEN;
    while (send(fds[0], fill, sizeof(fill), MSG_DONTWAIT) > 0) {
    }
    PS_CHECK(errno == EAGAIN || errno == EWOULDBLOCK);
}

static void test_send_timeout_errors(void) {
    int fds[2];
    ps_ws ws;
    int64_t start;
    int64_t elapsed;

    open_full_ws(&ws, fds);
    PS_CHECK(ps_ws_send_text(&ws, "x", 1, 0) == PS_ERR_INCOMPLETE);
    PS_CHECK(ps_ws_tx_pending(&ws));
    PS_CHECK(ws.state == PS_WS_OPEN);
    PS_CHECK(ps_ws_send_ping(&ws, 0) == PS_ERR_INCOMPLETE);
    ps_ws_destroy(&ws);
    close(fds[1]);

    open_full_ws(&ws, fds);
    start = ps_now_ms();
    PS_CHECK(ps_ws_send_text(&ws, "x", 1, 20) == PS_ERR_TIMEOUT);
    elapsed = ps_now_ms() - start;
    PS_CHECK(elapsed >= 10 && elapsed < 500);
    PS_CHECK(ps_ws_tx_pending(&ws));
    PS_CHECK(ws.state == PS_WS_OPEN);
    ps_ws_destroy(&ws);
    close(fds[1]);

    open_full_ws(&ws, fds);
    PS_CHECK(ps_ws_send_ping(&ws, 10) == PS_ERR_TIMEOUT);
    ps_ws_destroy(&ws);
    close(fds[1]);

    open_full_ws(&ws, fds);
    PS_CHECK(ps_ws_send_close(&ws, 1000, 10) == PS_ERR_TIMEOUT);
    ps_ws_destroy(&ws);
    close(fds[1]);
}

static void test_tls_websocket_rejected(void) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    ps_http_timeouts timeouts = fast_timeouts();
    ps_session session;
    ps_url url;
    ps_ws ws;
    int listener;
    int out_fd = -1;
    int flags;
    listener = socket(AF_INET, SOCK_STREAM, 0);
    PS_CHECK(listener >= 0);
    if (listener < 0) {
        return;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    PS_CHECK(bind(listener, (struct sockaddr *)&address, sizeof(address)) == 0);
    PS_CHECK(listen(listener, 1) == 0);
    PS_CHECK(getsockname(listener, (struct sockaddr *)&address, &address_length) == 0);
    memset(&url, 0, sizeof(url));
    snprintf(url.host, sizeof(url.host), "127.0.0.1");
    url.port = (uint16_t)ntohs(address.sin_port);
    url.tls = true;
    PS_CHECK(ps_ws_connect_start(&url, &out_fd) == PS_ERR_UNSUPPORTED);
    PS_CHECK(out_fd == -1);
    ps_ws_init(&ws);
    PS_CHECK(ps_ws_open_start(&ws, &url, "/websocket", NULL, &timeouts, ps_now_ms()) ==
             PS_ERR_UNSUPPORTED);
    PS_CHECK(ws.state == PS_WS_FAILED);
    PS_CHECK(ws.fd == -1);
    flags = fcntl(listener, F_GETFL, 0);
    PS_CHECK(flags >= 0);
    PS_CHECK(fcntl(listener, F_SETFL, flags | O_NONBLOCK) == 0);
    {
        int accepted = accept(listener, NULL, NULL);
        PS_CHECK(accepted < 0 && (errno == EAGAIN || errno == EWOULDBLOCK));
        if (accepted >= 0) {
            close(accepted);
        }
    }
    ps_ws_destroy(&ws);
    close(listener);
    ps_session_init(&session);
    PS_CHECK(ps_session_configure(&session, "https://127.0.0.1:1", NULL, NULL) ==
             PS_ERR_UNSUPPORTED);
}

static void test_init_resets_metadata_only(void) {
    ps_ws ws;
    ps_session session;
    memset(&ws, 0xA5, sizeof(ws));
    ws.rx[0] = 'R';
    ws.message[0] = 'M';
    ws.control[0] = 'C';
    ws.tx[0] = 'T';
    ws.header[0] = 'H';
    ws.header_rx[0] = 'X';
    ws.request[0] = 'Q';
    ws.key[0] = 'K';
    ps_ws_init(&ws);
    PS_CHECK(ws.fd == -1);
    PS_CHECK(ws.state == PS_WS_CLOSED);
    PS_CHECK(ws.rx_len == 0 && ws.rx_pos == 0);
    PS_CHECK(ws.header_have == 0 && ws.header_need == 2 && !ws.header_done);
    PS_CHECK(ws.payload_len == 0 && ws.payload_have == 0);
    PS_CHECK(ws.opcode == 0 && !ws.fin && !ws.fragmented && ws.fragment_opcode == 0);
    PS_CHECK(ws.message_len == 0 && ws.control_len == 0);
    PS_CHECK(ws.tx_len == 0 && ws.tx_pos == 0);
    PS_CHECK(ws.header_rx_len == 0 && ws.request_len == 0 && ws.request_sent == 0);
    PS_CHECK(ws.timeouts.connect_ms == 0 && ws.timeouts.write_ms == 0 && ws.timeouts.read_ms == 0 &&
             ws.timeouts.total_ms == 0);
    PS_CHECK(ws.handshake_deadline_ms == 0 && ws.stage_deadline_ms == 0);
    PS_CHECK(!ws.read_stage);
    PS_CHECK(ws.frames_in == 0 && ws.frames_out == 0 && ws.bytes_in == 0 && ws.bytes_out == 0);
    PS_CHECK(ws.rx[0] == 'R' && ws.message[0] == 'M' && ws.control[0] == 'C');
    PS_CHECK(ws.tx[0] == 'T' && ws.header[0] == 'H' && ws.header_rx[0] == 'X');
    PS_CHECK(ws.request[0] == 'Q' && ws.key[0] == 'K');

    memset(&session, 0xA5, sizeof(session));
    session.ws.rx[0] = 'R';
    session.arena[0] = 'A';
    session.tx[0] = 'T';
    session.console[0][0] = 'C';
    session.cmd_queue[0].intent.kind = PS_INTENT_HOME;
    ps_session_init(&session);
    PS_CHECK(session.url.host[0] == '\0' && session.url.port == 0 && !session.url.tls);
    PS_CHECK(session.token[0] == '\0');
    PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(session.status.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(!session.status.connected && !session.status.stale && !session.status.klippy_ready);
    PS_CHECK(session.status.command_result == PS_OK);
    PS_CHECK(session.status.error[0] == '\0');
    PS_CHECK(session.backoff_ms == PS_SESSION_BACKOFF_MIN_MS);
    PS_CHECK(session.auto_reconnect);
    PS_CHECK(session.ping_interval_ms == PS_SESSION_PING_MS);
    PS_CHECK(session.pong_timeout_ms == PS_SESSION_PONG_MS);
    PS_CHECK(session.stale_ms == PS_SNAPSHOT_FRESH_MS);
    PS_CHECK(session.snapshot.speed_factor == 1.0f);
    PS_CHECK(session.snapshot.flow_factor == 1.0f);
    PS_CHECK(session.capabilities.flags == 0 && session.capabilities.object_count == 0);
    PS_CHECK(session.server.firmware == PS_FIRMWARE_UNKNOWN);
    PS_CHECK(session.server.app == PS_APP_KIND_UNKNOWN);
    PS_CHECK(session.console_head == 0 && session.console_count == 0 && session.console_seq == 0);
    PS_CHECK(session.kinematics[0] == '\0');
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(session.gate.session_gen == 0 && session.gate.accepted_gen == 0);
    PS_CHECK(session.ws.fd == -1 && session.ws.state == PS_WS_CLOSED);
    PS_CHECK(session.ws.rx[0] == 'R' && session.arena[0] == 'A');
    PS_CHECK(session.tx[0] == 'T' && session.console[0][0] == 'C');
    PS_CHECK(session.cmd_queue[0].intent.kind == PS_INTENT_HOME);
}

int main(void) {
    load_fixtures();
    test_tls_websocket_rejected();
    test_init_resets_metadata_only();
    test_accept_key();
    test_secure_handshake_keys();
    test_send_timeout_errors();
    test_discovery_and_merge();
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
