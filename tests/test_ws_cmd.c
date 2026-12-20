/*
 * Purpose: Loopback tests for validated command submission, ACKs, and uncertainty.
 * Ownership: Each test owns its mock and session; no global state beyond fixtures.
 * Threading: Single test thread plus the mock listener thread.
 * Lifetime: Mock and session are stack values stopped before return.
 * Related: tests/test_ws.c, tests/ps_ws_test_support.h.
 */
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

static void run_session_for(ps_session *session, int64_t duration_ms) {
    int64_t start = ps_now_ms();
    while (ps_now_ms() - start < duration_ms) {
        ps_session_step(session, ps_now_ms());
        sleep_us(2000);
    }
}

/* Offline sessions must reject every mutating class without queueing or sending. */
static void submit_offline_mutations(ps_session *session) {
    ps_command_intent intents[4];
    uint32_t rejected = session->status.rejected_commands;
    uint32_t accepted = session->status.accepted_commands;
    uint64_t generation = ps_session_generation_get(session);
    size_t index;
    intents[0] = ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f);
    intents[1] = ps_intent_jog('X', 10.0f, 3000);
    intents[2] = ps_intent_home(PS_HOME_ALL);
    intents[3] = ps_intent_print_start("benchy.gcode");
    intents[3].confirmed = true;
    for (index = 0; index < sizeof(intents) / sizeof(intents[0]); index++) {
        intents[index].snapshot_gen = generation;
        PS_CHECK(ps_session_submit_intent(session, &intents[index], ps_now_ms()) == PS_ERR_IO);
        PS_CHECK(session->status.rejected_commands == rejected + (uint32_t)index + 1u);
        PS_CHECK(session->status.accepted_commands == accepted);
        PS_CHECK(session->status.command_result == PS_ERR_IO);
        PS_CHECK(session->cmd_queue_count == 0);
    }
}

static void test_command_offline_before_live(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    config.accept_commands = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    ps_session_set_control(&session, true);
    PS_CHECK(session.state == PS_SESSION_DISCONNECTED);
    PS_CHECK(!session.status.connected);
    submit_offline_mutations(&session);
    PS_CHECK(wait_live(&session, 3000));
    run_session_for(&session, 200);
    PS_CHECK(atomic_load(&mock.commands) == 0);
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(session.status.accepted_commands == 0);
    PS_CHECK(session.status.rejected_commands == 4);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_command_offline_after_disconnect(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    int64_t start;
    config.accept_commands = true;
    config.disconnect_after_subscribe = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    ps_session_set_control(&session, true);
    PS_CHECK(wait_live(&session, 3000));
    start = ps_now_ms();
    while (ps_now_ms() - start < 2000 && session.state == PS_SESSION_LIVE &&
           session.status.connected) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.state != PS_SESSION_LIVE);
    PS_CHECK(!session.status.connected);
    submit_offline_mutations(&session);
    PS_CHECK(wait_live(&session, 4000));
    PS_CHECK(atomic_load(&mock.connections) >= 2);
    run_session_for(&session, 200);
    PS_CHECK(atomic_load(&mock.commands) == 0);
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(session.status.accepted_commands == 0);
    PS_CHECK(session.status.rejected_commands == 4);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_command_ack(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    ps_command_intent intent;
    int64_t start;
    config.accept_commands = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    ps_session_set_control(&session, true);
    PS_CHECK(ps_session_control_enabled(&session));
    PS_CHECK(session.generation >= 1);
    intent = ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f);
    intent.snapshot_gen = ps_session_generation_get(&session);
    PS_CHECK(ps_session_submit_intent(&session, &intent, ps_now_ms()) == PS_OK);
    PS_CHECK(session.status.command_state == PS_CMD_INFLIGHT);
    start = ps_now_ms();
    while (ps_now_ms() - start < 1500 && session.status.command_state != PS_CMD_IDLE) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.status.command_state == PS_CMD_IDLE);
    PS_CHECK(session.status.command_result == PS_OK);
    PS_CHECK(session.status.accepted_commands == 1);
    PS_CHECK(session.status.rejected_commands == 0);
    PS_CHECK(atomic_load(&mock.commands) == 1);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
    PS_CHECK(strstr(mock.last_command, "M104 S200.0") != NULL);
    PS_CHECK(strstr(mock.last_command, "printer.gcode.script") != NULL);
}

static void test_command_read_only(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    ps_command_intent intent;
    int64_t start;
    config.accept_commands = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    intent = ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f);
    intent.snapshot_gen = ps_session_generation_get(&session);
    PS_CHECK(ps_session_submit_intent(&session, &intent, ps_now_ms()) == PS_ERR_READ_ONLY);
    PS_CHECK(session.status.rejected_commands == 1);
    start = ps_now_ms();
    while (ps_now_ms() - start < 300) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(atomic_load(&mock.commands) == 0);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_command_uncertain_no_retry(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    ps_command_intent intent;
    int64_t start;
    uint64_t generation;
    config.accept_commands = true;
    config.disconnect_on_command = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    ps_session_set_control(&session, true);
    generation = ps_session_generation_get(&session);
    intent = ps_intent_heater(PS_HEATER_BED, 60.0f);
    intent.snapshot_gen = generation;
    PS_CHECK(ps_session_submit_intent(&session, &intent, ps_now_ms()) == PS_OK);
    start = ps_now_ms();
    while (ps_now_ms() - start < 3000 && session.status.command_state != PS_CMD_UNCERTAIN) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.status.command_state == PS_CMD_UNCERTAIN);
    PS_CHECK(session.status.command_result == PS_ERR_UNCERTAIN);
    start = ps_now_ms();
    while (ps_now_ms() - start < 4000 && session.state != PS_SESSION_LIVE) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.state == PS_SESSION_LIVE);
    PS_CHECK(atomic_load(&mock.connections) >= 2);
    for (start = ps_now_ms(); ps_now_ms() - start < 300;) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(atomic_load(&mock.commands) == 1);
    PS_CHECK(ps_session_generation_get(&session) > generation);
    PS_CHECK(ps_session_submit_intent(&session, &intent, ps_now_ms()) == PS_ERR_STALE);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void test_command_queue_dropped_on_disconnect(void) {
    ps_ws_mock mock;
    ps_ws_mock_config config = base_config();
    ps_session session;
    ps_command_intent first;
    ps_command_intent queued;
    int64_t start;
    uint64_t generation;
    config.accept_commands = true;
    config.disconnect_on_command = true;
    PS_CHECK(ps_ws_mock_start(&mock, &config) == PS_OK);
    session_setup(&session, &mock);
    PS_CHECK(wait_live(&session, 3000));
    ps_session_set_control(&session, true);
    generation = ps_session_generation_get(&session);
    first = ps_intent_heater(PS_HEATER_BED, 60.0f);
    first.snapshot_gen = generation;
    queued = ps_intent_heater(PS_HEATER_TOOLHEAD, 210.0f);
    queued.snapshot_gen = generation;
    PS_CHECK(ps_session_submit_intent(&session, &first, ps_now_ms()) == PS_OK);
    PS_CHECK(session.cmd_state == PS_CMD_INFLIGHT);
    PS_CHECK(ps_session_submit_intent(&session, &queued, ps_now_ms()) == PS_OK);
    PS_CHECK(session.cmd_queue_count == 1);
    PS_CHECK(session.status.accepted_commands == 2);
    start = ps_now_ms();
    while (ps_now_ms() - start < 3000 && session.status.command_state != PS_CMD_UNCERTAIN) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.status.command_state == PS_CMD_UNCERTAIN);
    PS_CHECK(session.cmd_queue_count == 0);
    start = ps_now_ms();
    while (ps_now_ms() - start < 4000 && session.state != PS_SESSION_LIVE) {
        ps_session_step(&session, ps_now_ms());
        sleep_us(2000);
    }
    PS_CHECK(session.state == PS_SESSION_LIVE);
    PS_CHECK(atomic_load(&mock.connections) >= 2);
    run_session_for(&session, 300);
    PS_CHECK(atomic_load(&mock.commands) == 1);
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(ps_session_generation_get(&session) > generation);
    PS_CHECK(ps_session_submit_intent(&session, &queued, ps_now_ms()) == PS_ERR_STALE);
    run_session_for(&session, 100);
    PS_CHECK(atomic_load(&mock.commands) == 1);
    ps_session_shutdown(&session);
    ps_ws_mock_stop(&mock);
}

static void check_command_result(char *json_text, uint32_t id, ps_err_t expected) {
    ps_session session;
    ps_json_doc document;
    ps_session_init(&session);
    session.cmd_state = PS_CMD_INFLIGHT;
    session.cmd_id = id;
    session.cmd_deadline_ms = 1234;
    session.cmd_result = PS_ERR_IO;
    session.status.command_state = PS_CMD_INFLIGHT;
    session.status.command_result = PS_ERR_IO;
    PS_CHECK(ps_json_parse(json_text, strlen(json_text), session.arena, sizeof(session.arena),
                           &document) == PS_OK);
    PS_CHECK(ps_session_cmd_handle_result(&session, id, document.root));
    PS_CHECK(session.cmd_result == expected);
    PS_CHECK(session.status.command_result == expected);
    PS_CHECK(session.cmd_state == PS_CMD_IDLE);
    PS_CHECK(session.status.command_state == PS_CMD_IDLE);
    PS_CHECK(session.cmd_id == 0);
    PS_CHECK(session.cmd_deadline_ms == 0);
    ps_json_release(&document);
}

static void test_command_result_variants(void) {
    char null_result[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":null}";
    char object_result[] = "{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"ok\":true}}";
    char missing_result[] = "{\"jsonrpc\":\"2.0\",\"id\":3}";
    char error_object[] = "{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":null,\"error\":{\"code\":-1}}";
    char error_string[] = "{\"jsonrpc\":\"2.0\",\"id\":5,\"result\":null,\"error\":\"boom\"}";
    check_command_result(null_result, 1, PS_OK);
    check_command_result(object_result, 2, PS_OK);
    check_command_result(missing_result, 3, PS_ERR_PROTOCOL);
    check_command_result(error_object, 4, PS_ERR_PROTOCOL);
    check_command_result(error_string, 5, PS_ERR_PROTOCOL);
}

static void test_command_backpressure(void) {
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

static void test_blocked_pong_deadlines(void) {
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

int main(void) {
    load_fixtures();
    test_command_offline_before_live();
    test_command_offline_after_disconnect();
    test_command_ack();
    test_command_backpressure();
    test_blocked_pong_deadlines();
    test_command_read_only();
    test_command_uncertain_no_retry();
    test_command_queue_dropped_on_disconnect();
    test_command_result_variants();
    return ps_test_report("ws_cmd");
}
