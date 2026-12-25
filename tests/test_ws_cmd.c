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

static uint32_t g_completed_tags[8];
static ps_err_t g_completed_errors[8];
static unsigned g_completed_count;
static ps_session *g_reenter_session;
static ps_command_intent g_reenter_intent;
static ps_err_t g_reenter_result;
static unsigned g_reenter_calls;

static void reset_completions(void) {
    memset(g_completed_tags, 0, sizeof(g_completed_tags));
    memset(g_completed_errors, 0, sizeof(g_completed_errors));
    g_completed_count = 0;
    g_reenter_session = NULL;
    g_reenter_calls = 0;
    g_reenter_result = PS_OK;
}

static void record_completion(uint32_t tag, ps_err_t error) {
    if (g_completed_count < 8) {
        g_completed_tags[g_completed_count] = tag;
        g_completed_errors[g_completed_count] = error;
    }
    g_completed_count++;
}

static void reentrant_completion(uint32_t tag, ps_err_t error) {
    record_completion(tag, error);
    if (g_reenter_session != NULL && g_reenter_calls == 0 && tag == 88) {
        g_reenter_calls++;
        g_reenter_result =
            ps_session_submit_intent(g_reenter_session, &g_reenter_intent, ps_now_ms());
    }
}

static void configure_live_session(ps_session *session, int sockets[2]) {
    ps_session_init(session);
    session->ws.fd = sockets[0];
    session->ws.state = PS_WS_OPEN;
    session->state = PS_SESSION_LIVE;
    session->status.state = PS_SESSION_LIVE;
    session->generation = 1;
    session->status.connected = true;
    session->status.klippy_ready = true;
    session->snapshot.state = PS_PRINT_STANDBY;
    session->snapshot.hotend.present = true;
    session->snapshot.bed.present = true;
    session->capabilities.flags = PS_CAP_EXTRUDER | PS_CAP_HEATER_BED;
    session->timeouts.write_ms = 0;
    ps_session_set_control(session, true);
    ps_snapshot_touch(&session->snapshot, ps_now_ms());
}

static void test_command_send_failure_completion_tag(void) {
    int sockets[2];
    ps_session session;
    ps_command_intent intent;
    PS_CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    configure_live_session(&session, sockets);
    session.command_completed = record_completion;
    close(sockets[1]);
    reset_completions();
    intent = ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f);
    intent.snapshot_gen = session.generation;
    intent.completion_tag = 77;
    PS_CHECK(ps_session_submit_intent(&session, &intent, ps_now_ms()) == PS_ERR_UNCERTAIN);
    PS_CHECK(g_completed_count == 1);
    PS_CHECK(g_completed_tags[0] == 77);
    PS_CHECK(g_completed_errors[0] == PS_ERR_UNCERTAIN);
    PS_CHECK(session.status.command_state == PS_CMD_UNCERTAIN);
    PS_CHECK(session.status.rejected_commands == 1);
    PS_CHECK(session.cmd_completion_tag == 0);
    ps_session_shutdown(&session);
}

static void test_command_uncertain_queue_and_reject(void) {
    int sockets[2];
    ps_session session;
    ps_command_intent first;
    ps_command_intent second;
    ps_command_intent third;
    PS_CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    configure_live_session(&session, sockets);
    session.command_completed = record_completion;
    reset_completions();
    first = ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f);
    first.snapshot_gen = session.generation;
    first.completion_tag = 11;
    second = ps_intent_heater(PS_HEATER_BED, 60.0f);
    second.snapshot_gen = session.generation;
    second.completion_tag = 22;
    PS_CHECK(ps_session_submit_intent(&session, &first, ps_now_ms()) == PS_OK);
    PS_CHECK(session.cmd_state == PS_CMD_INFLIGHT);
    PS_CHECK(ps_session_submit_intent(&session, &second, ps_now_ms()) == PS_OK);
    PS_CHECK(session.cmd_queue_count == 1);
    ps_session_cmd_step(&session, ps_now_ms() + (int64_t)PS_CMD_TIMEOUT_MS + 1);
    PS_CHECK(session.cmd_state == PS_CMD_UNCERTAIN);
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(g_completed_count == 2);
    PS_CHECK(g_completed_tags[0] == 22 && g_completed_errors[0] == PS_ERR_IO);
    PS_CHECK(g_completed_tags[1] == 11 && g_completed_errors[1] == PS_ERR_UNCERTAIN);
    third = ps_intent_heater(PS_HEATER_TOOLHEAD, 180.0f);
    third.snapshot_gen = session.generation;
    third.completion_tag = 33;
    PS_CHECK(ps_session_submit_intent(&session, &third, ps_now_ms()) == PS_ERR_UNCERTAIN);
    PS_CHECK(session.cmd_state == PS_CMD_UNCERTAIN);
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(g_completed_count == 2);
    PS_CHECK(session.status.rejected_commands == 1);
    PS_CHECK(session.status.accepted_commands == 2);
    ps_session_shutdown(&session);
    close(sockets[1]);
}

static void test_command_reentrant_completion(void) {
    int sockets[2];
    ps_session session;
    ps_command_intent intent;
    PS_CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    configure_live_session(&session, sockets);
    session.command_completed = reentrant_completion;
    close(sockets[1]);
    reset_completions();
    g_reenter_session = &session;
    g_reenter_intent = ps_intent_heater(PS_HEATER_BED, 60.0f);
    g_reenter_intent.snapshot_gen = session.generation;
    g_reenter_intent.completion_tag = 89;
    intent = ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f);
    intent.snapshot_gen = session.generation;
    intent.completion_tag = 88;
    PS_CHECK(ps_session_submit_intent(&session, &intent, ps_now_ms()) == PS_ERR_UNCERTAIN);
    PS_CHECK(g_reenter_calls == 1);
    PS_CHECK(g_reenter_result == PS_ERR_UNCERTAIN);
    PS_CHECK(g_completed_count == 1);
    PS_CHECK(g_completed_tags[0] == 88 && g_completed_errors[0] == PS_ERR_UNCERTAIN);
    PS_CHECK(session.cmd_state == PS_CMD_UNCERTAIN);
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(session.status.rejected_commands == 2);
    ps_session_shutdown(&session);
}

static void test_command_immediate_incomplete(void) {
    int sockets[2];
    int flags;
    int size = 4096;
    char fill[1024];
    char drain[4096];
    ps_session session;
    ps_command_intent intent;
    int64_t now;
    PS_CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    flags = fcntl(sockets[0], F_GETFL, 0);
    PS_CHECK(flags >= 0);
    PS_CHECK(fcntl(sockets[0], F_SETFL, flags | O_NONBLOCK) == 0);
    (void)setsockopt(sockets[0], SOL_SOCKET, SO_SNDBUF, &size, sizeof(size));
    memset(fill, 'f', sizeof(fill));
    while (send(sockets[0], fill, sizeof(fill), MSG_DONTWAIT) > 0) {
    }
    configure_live_session(&session, sockets);
    session.command_completed = record_completion;
    reset_completions();
    PS_CHECK(ps_ws_send_ping(&session.ws, 0) == PS_ERR_INCOMPLETE);
    PS_CHECK(ps_ws_tx_pending(&session.ws));
    now = ps_now_ms();
    intent = ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f);
    intent.snapshot_gen = session.generation;
    intent.completion_tag = 55;
    PS_CHECK(ps_session_submit_intent(&session, &intent, now) == PS_OK);
    PS_CHECK(session.cmd_state == PS_CMD_IDLE);
    PS_CHECK(session.cmd_queue_count == 1);
    PS_CHECK(session.status.accepted_commands == 1);
    PS_CHECK(g_completed_count == 0);
    while (recv(sockets[1], drain, sizeof(drain), MSG_DONTWAIT) > 0) {
    }
    ps_session_cmd_step(&session, now);
    PS_CHECK(session.cmd_queue_count == 0);
    PS_CHECK(session.cmd_state == PS_CMD_INFLIGHT);
    PS_CHECK(session.cmd_completion_tag == 55);
    ps_session_shutdown(&session);
    close(sockets[1]);
}

int main(void) {
    load_fixtures();
    test_command_send_failure_completion_tag();
    test_command_uncertain_queue_and_reject();
    test_command_reentrant_completion();
    test_command_immediate_incomplete();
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
