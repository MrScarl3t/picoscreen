/*
 * Purpose: Loopback tests for validated command submission, ACKs, and uncertainty.
 * Ownership: Each test owns its mock and session; no global state beyond fixtures.
 * Threading: Single test thread plus the mock listener thread.
 * Lifetime: Mock and session are stack values stopped before return.
 * Related: tests/test_ws.c, tests/ps_ws_test_support.h.
 */
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>

#include "core/ps_intent.h"
#include "net/ps_json.h"
#include "net/ps_session_internal.h"
#include "ps_ws_test_support.h"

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

int main(void) {
    load_fixtures();
    test_command_ack();
    test_command_read_only();
    test_command_uncertain_no_retry();
    test_command_result_variants();
    return ps_test_report("ws_cmd");
}
