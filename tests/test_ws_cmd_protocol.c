/*
 * Purpose: Loopback tests for validated command submission, ACKs, and uncertainty.
 * Ownership: Each test owns its mock and session; no global state beyond fixtures.
 * Threading: Single test thread plus the mock listener thread.
 * Lifetime: Mock and session are stack values stopped before return.
 * Related: tests/test_ws.c, tests/ps_ws_test_support.h.
 */
#include "test_ws_cmd_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_intent.h"
#include "net/ps_json.h"
#include "net/ps_session_internal.h"
#include "ps_ws_test_support.h"

static uint32_t completed_tag;
static ps_err_t completed_error;

static void record_completion(uint32_t tag, ps_err_t error) {
    completed_tag = tag;
    completed_error = error;
}

static void check_command_result(char *json_text, uint32_t id, ps_err_t expected) {
    ps_session session;
    ps_json_doc document;
    ps_session_init(&session);
    session.cmd_state = PS_CMD_INFLIGHT;
    session.cmd_id = id;
    session.cmd_completion_tag = id + 100;
    session.command_completed = record_completion;
    completed_tag = 0;
    session.cmd_deadline_ms = 1234;
    session.cmd_result = PS_ERR_IO;
    session.status.command_state = PS_CMD_INFLIGHT;
    session.status.command_result = PS_ERR_IO;
    PS_CHECK(ps_json_parse(json_text, strlen(json_text), session.arena, sizeof(session.arena),
                           &document) == PS_OK);
    PS_CHECK(!ps_session_cmd_handle_result(&session, id + 1, document.root));
    PS_CHECK(completed_tag == 0);
    PS_CHECK(ps_session_cmd_handle_result(&session, id, document.root));
    PS_CHECK(completed_tag == id + 100 && completed_error == expected);
    PS_CHECK(session.cmd_completion_tag == 0);
    PS_CHECK(session.cmd_result == expected);
    PS_CHECK(session.status.command_result == expected);
    PS_CHECK(session.cmd_state == PS_CMD_IDLE);
    PS_CHECK(session.status.command_state == PS_CMD_IDLE);
    PS_CHECK(session.cmd_id == 0);
    PS_CHECK(session.cmd_deadline_ms == 0);
    ps_json_release(&document);
}

void test_command_result_variants(void) {
    char null_result[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":null}";
    char object_result[] = "{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"ok\":true}}";
    char missing_result[] = "{\"jsonrpc\":\"2.0\",\"id\":3}";
    char null_error[] = "{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":null,\"error\":null}";
    char error_object[] = "{\"jsonrpc\":\"2.0\",\"id\":5,\"result\":null,\"error\":{\"code\":-1}}";
    char error_string[] = "{\"jsonrpc\":\"2.0\",\"id\":6,\"result\":null,\"error\":\"boom\"}";
    char error_bool[] = "{\"jsonrpc\":\"2.0\",\"id\":7,\"result\":null,\"error\":true}";
    char error_number[] = "{\"jsonrpc\":\"2.0\",\"id\":8,\"result\":null,\"error\":3}";
    char error_array[] = "{\"jsonrpc\":\"2.0\",\"id\":9,\"result\":null,\"error\":[]}";
    check_command_result(null_result, 1, PS_OK);
    check_command_result(object_result, 2, PS_OK);
    check_command_result(missing_result, 3, PS_ERR_PROTOCOL);
    check_command_result(null_error, 4, PS_OK);
    check_command_result(error_object, 5, PS_ERR_PROTOCOL);
    check_command_result(error_string, 6, PS_ERR_PROTOCOL);
    check_command_result(error_bool, 7, PS_ERR_PROTOCOL);
    check_command_result(error_number, 8, PS_ERR_PROTOCOL);
    check_command_result(error_array, 9, PS_ERR_PROTOCOL);
}

void test_command_backpressure(void) {
    int sockets[2];
    int result = socketpair(AF_UNIX, SOCK_STREAM, 0, sockets);
    PS_CHECK(result == 0);
    if (result != 0)
        return;
    ps_session session;
    ps_session_init(&session);
    session.ws.fd = sockets[0];
    session.ws.state = PS_WS_OPEN;
    session.state = PS_SESSION_LIVE;
    session.generation = 1;
    session.status.connected = true;
    session.status.klippy_ready = true;
    session.snapshot.state = PS_PRINT_STANDBY;
    session.snapshot.hotend.present = true;
    session.capabilities.flags = PS_CAP_EXTRUDER;
    session.timeouts.write_ms = 0;
    ps_session_set_control(&session, true);
    int64_t now = ps_now_ms();
    ps_snapshot_touch(&session.snapshot, now);
    char buffer[1024] = {0};
    while (send(sockets[0], buffer, sizeof(buffer), MSG_DONTWAIT) > 0) {
    }
    while (send(sockets[0], buffer, 1, MSG_DONTWAIT) > 0) {
    }
    PS_CHECK(errno == EAGAIN || errno == EWOULDBLOCK);
    ps_command_intent intent = ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f);
    intent.snapshot_gen = session.generation;
    int flags = fcntl(sockets[0], F_GETFL);
    PS_CHECK(fcntl(sockets[0], F_SETFL, flags | O_NONBLOCK) == 0);
    PS_CHECK(ps_session_submit_intent(&session, &intent, now) == PS_OK);
    PS_CHECK(session.cmd_state == PS_CMD_INFLIGHT && session.cmd_id != 0);
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(ps_ws_tx_pending(&session.ws));

    static const char READY[] = "{\"jsonrpc\":\"2.0\",\"method\":\"notify_klippy_ready\"}";
    session.started = true;
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)READY, strlen(READY), now) == PS_OK);
    PS_CHECK(session.state == PS_SESSION_DISCOVERING);
    PS_CHECK(session.deferred == PS_SESSION_PENDING_OBJECTS);

    while (recv(sockets[1], buffer, sizeof(buffer), MSG_DONTWAIT) > 0) {
    }
    PS_CHECK(ps_ws_flush(&session.ws) == PS_OK);
    PS_CHECK(session.ws.frames_out == 1);
    ps_session_step(&session, now);
    PS_CHECK(session.state == PS_SESSION_DISCOVERING);
    PS_CHECK(session.deferred == PS_SESSION_PENDING_NONE);
    PS_CHECK(session.pending == PS_SESSION_PENDING_OBJECTS);
    PS_CHECK(session.ws.frames_out == 2);
    PS_CHECK(session.cmd_state == PS_CMD_INFLIGHT && session.cmd_id != session.pending_id);
    ps_session_shutdown(&session);
    close(sockets[1]);
}

void test_blocked_pong_deadlines(void) {
    int sockets[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sockets) != 0) {
        PS_CHECK(false);
        return;
    }
    ps_session session;
    ps_session_init(&session);
    session.started = true;
    session.ws.fd = sockets[0];
    session.ws.state = PS_WS_OPEN;
    session.state = PS_SESSION_LIVE;
    session.timeouts.write_ms = 1000;
    int64_t now = ps_now_ms();
    session.last_ping_ms = now;
    session.cmd_state = PS_CMD_INFLIGHT;
    session.cmd_id = 1;
    session.cmd_deadline_ms = now + 100;
    char buffer[1024] = {0};
    while (send(sockets[0], buffer, sizeof(buffer), MSG_DONTWAIT) > 0) {
    }
    while (send(sockets[0], buffer, 1, MSG_DONTWAIT) > 0) {
    }
    PS_CHECK(ps_ws_send_text(&session.ws, "x", 1, 0) == PS_ERR_INCOMPLETE);
    static const uint8_t PING[] = {0x89, 0x00};
    PS_CHECK(send(sockets[1], PING, sizeof(PING), 0) == (ssize_t)sizeof(PING));
    ps_session_step(&session, now);
    PS_CHECK(session.pong_pending && session.tx_deadline_ms == now + 1000);
    ps_session_step(&session, now + 100);
    PS_CHECK(session.state == PS_SESSION_LIVE && session.cmd_state == PS_CMD_UNCERTAIN);
    ps_session_step(&session, now + 1000);
    PS_CHECK(session.state == PS_SESSION_BACKOFF && session.tx_deadline_ms == 0);
    PS_CHECK(!session.pong_pending);
    close(sockets[1]);
}
