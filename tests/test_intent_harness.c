#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/ps_intent.h"
#include "core/ps_snapshot.h"
#include "net/ps_cmd.h"
#include "ps_test_util.h"
#include "test_intent_internal.h"

ps_snapshot snap;
ps_capabilities caps;
ps_intent_context context;
ps_intent_gate gate;

static void reset_intent_state(void) {
    memset(&snap, 0, sizeof(snap));
    ps_snapshot_init(&snap);
    snap.state = PS_PRINT_STANDBY;
    snap.hotend.present = true;
    snap.hotend.current_c = 220.0f;
    snap.bed.present = true;
    snap.bed.current_c = 60.0f;
    snap.chamber.present = true;
    snap.chamber.current_c = 30.0f;
    snap.homed_axes = 0x07u;
    ps_snapshot_touch(&snap, 1000);
    memset(&caps, 0, sizeof(caps));
    caps.flags = 0xFFFFFFFFu;
    memset(&gate, 0, sizeof(gate));
    gate.session_gen = 7;
    memset(&context, 0, sizeof(context));
    context.snapshot = &snap;
    context.caps = &caps;
    context.now_ms = 1500;
    context.session = PS_INTENT_CONTROL;
    context.firmware = PS_FIRMWARE_UNKNOWN;
}

void setup(void) {
    reset_intent_state();
}

void teardown(void) {
    memset(&context, 0, sizeof(context));
    memset(&gate, 0, sizeof(gate));
}

ps_err_t check_intent(ps_command_intent intent) {
    intent.snapshot_gen = 7;
    return ps_intent_validate(&intent, &context, &gate);
}

void expect_text(ps_command_intent intent, ps_cmd_method method, const char *params) {
    ps_cmd_method got = PS_CMD_GCODE_SCRIPT;
    char buffer[PS_CMD_PARAMS_MAX];
    size_t length = 0;
    PS_CHECK(ps_cmd_encode(&intent, &caps, &got, buffer, sizeof(buffer), &length) == PS_OK);
    PS_CHECK(got == method);
    PS_CHECK(strcmp(buffer, params) == 0);
    PS_CHECK(length == strlen(params));
}
