#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/ps_intent.h"
#include "core/ps_snapshot.h"
#include "net/ps_cmd.h"
#include "ps_test_util.h"

static ps_snapshot snap;
static ps_capabilities caps;
static ps_intent_context context;
static ps_intent_gate gate;

static void setup(void) {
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
    gate.session_gen = 7;
    gate.accepted_gen = 0;
    context.snapshot = &snap;
    context.caps = &caps;
    context.now_ms = 1500;
    context.session = PS_INTENT_CONTROL;
}

static ps_err_t check_intent(ps_command_intent intent) {
    intent.snapshot_gen = 7;
    return ps_intent_validate(&intent, &context, &gate);
}

static void test_valid_kinds(void) {
    ps_command_intent intent;
    setup();
    PS_CHECK(check_intent(ps_intent_home(PS_HOME_ALL)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_jog('X', 10.0f, 3000)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_jog('Z', -1.5f, 600)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_motors_off()) == PS_OK);
    PS_CHECK(check_intent(ps_intent_extrude(0, 5.0f, 5.0f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_heater(PS_HEATER_BED, 60.0f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_heater(PS_HEATER_CHAMBER, 40.0f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_preheat(0)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_cooldown()) == PS_OK);
    PS_CHECK(check_intent(ps_intent_fan(0, 100)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_light(0, 50)) == PS_OK);
    intent = ps_intent_print_start("benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_estop(PS_ESTOP_PROMPT);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    snap.state = PS_PRINT_PRINTING;
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_PAUSE)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_tune_speed(100)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_tune_flow(100)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_zoffset(0.01f)) == PS_OK);
    intent = ps_intent_print(PS_INTENT_PRINT_CANCEL);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_motors_off();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    snap.state = PS_PRINT_PAUSED;
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_RESUME)) == PS_OK);
    PS_CHECK(gate.accepted_gen == 7);
}

static void test_session_and_freshness(void) {
    setup();
    context.session = PS_INTENT_READ_ONLY;
    PS_CHECK(check_intent(ps_intent_home(PS_HOME_ALL)) == PS_ERR_READ_ONLY);
    PS_CHECK(check_intent(ps_intent_estop(PS_ESTOP_HARD)) == PS_ERR_READ_ONLY);
    context.session = PS_INTENT_OFFLINE;
    PS_CHECK(check_intent(ps_intent_home(PS_HOME_ALL)) == PS_ERR_IO);
    setup();
    context.now_ms = 3001;
    PS_CHECK(check_intent(ps_intent_home(PS_HOME_ALL)) == PS_ERR_STALE);
    PS_CHECK(check_intent(ps_intent_estop(PS_ESTOP_HARD)) == PS_OK);
    setup();
    context.now_ms = 9000;
    PS_CHECK(check_intent(ps_intent_estop(PS_ESTOP_PROMPT)) == PS_ERR_CONFIRM_REQUIRED);
}

static void test_generation(void) {
    ps_command_intent intent = ps_intent_home(PS_HOME_ALL);
    setup();
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_ERR_INVALID);
    intent.snapshot_gen = 6;
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_ERR_STALE);
    intent.snapshot_gen = 8;
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_ERR_STALE);
    intent.snapshot_gen = 7;
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_OK);
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_OK);
    gate.accepted_gen = 8;
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_ERR_STALE);
    setup();
    context.caps = NULL;
    PS_CHECK(check_intent(ps_intent_fan(0, 50)) == PS_ERR_UNSUPPORTED);
}

static void test_capabilities(void) {
    setup();
    caps.flags = PS_CAP_GCODE_MOVE | PS_CAP_EXTRUDER | PS_CAP_HEATER_BED;
    PS_CHECK(check_intent(ps_intent_fan(0, 50)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_light(0, 50)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_heater(PS_HEATER_CHAMBER, 40.0f)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_PAUSE)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_home(PS_HOME_ALL)) == PS_OK);
}

static void test_bounds(void) {
    ps_command_intent intent;
    setup();
    PS_CHECK(check_intent(ps_intent_heater(PS_HEATER_TOOLHEAD, 301.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_heater(PS_HEATER_BED, 121.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_heater(PS_HEATER_CHAMBER, 71.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_heater(PS_HEATER_TOOLHEAD, -1.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_fan(0, 101)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_light(3, 50)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_tune_speed(0)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_zoffset(6.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_jog('X', 101.0f, 3000)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_jog('X', 10.0f, 0)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_jog('A', 10.0f, 3000)) == PS_ERR_INVALID);
    snap.homed_axes = 0;
    PS_CHECK(check_intent(ps_intent_jog('X', 10.0f, 3000)) == PS_ERR_INVALID);
    snap.homed_axes = 0x01u;
    PS_CHECK(check_intent(ps_intent_jog('X', 10.0f, 3000)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_jog('Z', 10.0f, 3000)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_home(PS_HOME_ALL)) == PS_OK);
    snap.hotend.current_c = 20.0f;
    PS_CHECK(check_intent(ps_intent_extrude(0, 5.0f, 5.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_extrude(0, -5.0f, 5.0f)) == PS_OK);
    snap.hotend.current_c = 220.0f;
    PS_CHECK(check_intent(ps_intent_extrude(0, 0.0f, 5.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_extrude(0, 5.0f, 0.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_extrude(0, 5.0f, 0.05f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_extrude(1, 5.0f, 5.0f)) == PS_ERR_UNSUPPORTED);
    snap.state = PS_PRINT_PRINTING;
    PS_CHECK(check_intent(ps_intent_jog('X', 10.0f, 3000)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_home(PS_HOME_ALL)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_extrude(0, 5.0f, 5.0f)) == PS_ERR_INVALID);
    snap.state = PS_PRINT_PAUSED;
    PS_CHECK(check_intent(ps_intent_jog('X', 10.0f, 3000)) == PS_OK);
    intent = ps_intent_estop(PS_ESTOP_HARD);
    intent.confirmed = true;
    intent.data.estop.mode = (ps_estop_mode)99;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
}

static void test_filenames(void) {
    char name[140];
    setup();
    PS_CHECK(check_intent(ps_intent_print_start("../secret.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("sub/benchy.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("sub\\benchy.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("bad\tname.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("a\"b.gcode")) == PS_ERR_INVALID);
    memset(name, 'a', sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    PS_CHECK(check_intent(ps_intent_print_start(name)) == PS_ERR_INVALID);
    name[PS_FILENAME_MAX - 1] = '\0';
    PS_CHECK(check_intent(ps_intent_print_start(name)) == PS_ERR_CONFIRM_REQUIRED);
}

static void test_confirmation(void) {
    ps_command_intent intent;
    setup();
    PS_CHECK(check_intent(ps_intent_print_start("benchy.gcode")) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_print_start("benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_CANCEL)) == PS_ERR_INVALID);
    snap.state = PS_PRINT_PRINTING;
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_CANCEL)) == PS_ERR_CONFIRM_REQUIRED);
    PS_CHECK(check_intent(ps_intent_motors_off()) == PS_ERR_CONFIRM_REQUIRED);
    PS_CHECK(check_intent(ps_intent_estop(PS_ESTOP_PROMPT)) == PS_ERR_CONFIRM_REQUIRED);
    PS_CHECK(check_intent(ps_intent_estop(PS_ESTOP_SAFE)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_estop(PS_ESTOP_HARD)) == PS_OK);
    PS_CHECK(!ps_intent_needs_confirm(&(ps_command_intent){0}, PS_PRINT_PRINTING));
}

static void test_print_state(void) {
    setup();
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_PAUSE)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_RESUME)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_tune_speed(100)) == PS_ERR_INVALID);
    snap.state = PS_PRINT_PAUSED;
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_PAUSE)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print(PS_INTENT_PRINT_RESUME)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_print_start("other.gcode")) == PS_ERR_INVALID);
}

static void expect_text(ps_command_intent intent, ps_cmd_method method, const char *params) {
    ps_cmd_method got = PS_CMD_GCODE_SCRIPT;
    char buffer[PS_CMD_PARAMS_MAX];
    size_t length = 0;
    PS_CHECK(ps_cmd_encode(&intent, &caps, &got, buffer, sizeof(buffer), &length) == PS_OK);
    PS_CHECK(got == method);
    PS_CHECK(strcmp(buffer, params) == 0);
    PS_CHECK(length == strlen(params));
}

static void test_encoding(void) {
    setup();
    expect_text(ps_intent_home(PS_HOME_ALL), PS_CMD_GCODE_SCRIPT, "{\"script\":\"G28\"}");
    expect_text(ps_intent_home(PS_HOME_XY), PS_CMD_GCODE_SCRIPT, "{\"script\":\"G28 X Y\"}");
    expect_text(ps_intent_jog('X', 10.0f, 3000), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SAVE_GCODE_STATE NAME=picoscreen\\nG91\\nG1 X10.000 F3000\\n"
                "RESTORE_GCODE_STATE NAME=picoscreen\"}");
    expect_text(ps_intent_motors_off(), PS_CMD_GCODE_SCRIPT, "{\"script\":\"M84\"}");
    expect_text(ps_intent_extrude(0, 5.0f, 5.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SAVE_GCODE_STATE NAME=picoscreen\\nM83\\nG1 E5.000 F300\\n"
                "RESTORE_GCODE_STATE NAME=picoscreen\"}");
    expect_text(ps_intent_heater(PS_HEATER_TOOLHEAD, 200.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"M104 S200.0\"}");
    expect_text(ps_intent_heater(PS_HEATER_BED, 60.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"M140 S60.0\"}");
    expect_text(ps_intent_heater(PS_HEATER_CHAMBER, 40.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"M141 S40.0\"}");
    expect_text(ps_intent_preheat(0), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"M104 S205.0\\nM140 S60.0\"}");
    expect_text(ps_intent_cooldown(), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"M104 S0\\nM140 S0\\nM141 S0\"}");
    expect_text(ps_intent_fan(0, 100), PS_CMD_GCODE_SCRIPT, "{\"script\":\"M106 P0 S255\"}");
    expect_text(ps_intent_fan(1, 50), PS_CMD_GCODE_SCRIPT, "{\"script\":\"M106 P1 S128\"}");
    expect_text(ps_intent_light(0, 50), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SET_LED LED=light0 WHITE=0.50\"}");
    expect_text(ps_intent_tune_speed(110), PS_CMD_GCODE_SCRIPT, "{\"script\":\"M220 S110\"}");
    expect_text(ps_intent_tune_flow(95), PS_CMD_GCODE_SCRIPT, "{\"script\":\"M221 S95\"}");
    expect_text(ps_intent_zoffset(-0.02f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SET_GCODE_OFFSET Z_ADJUST=-0.020 MOVE=1\"}");
    expect_text(ps_intent_print_start("benchy.gcode"), PS_CMD_PRINT_START,
                "{\"filename\":\"benchy.gcode\"}");
    expect_text(ps_intent_print_start("a\"b.gcode"), PS_CMD_PRINT_START,
                "{\"filename\":\"a\\\"b.gcode\"}");
    expect_text(ps_intent_print(PS_INTENT_PRINT_PAUSE), PS_CMD_PRINT_PAUSE, "{}");
    expect_text(ps_intent_print(PS_INTENT_PRINT_RESUME), PS_CMD_PRINT_RESUME, "{}");
    expect_text(ps_intent_print(PS_INTENT_PRINT_CANCEL), PS_CMD_PRINT_CANCEL, "{}");
    expect_text(ps_intent_estop(PS_ESTOP_PROMPT), PS_CMD_EMERGENCY_STOP, "{}");
    expect_text(ps_intent_estop(PS_ESTOP_HARD), PS_CMD_EMERGENCY_STOP, "{}");
    expect_text(ps_intent_estop(PS_ESTOP_SAFE), PS_CMD_GCODE_SCRIPT, "{\"script\":\"M112\"}");
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_GCODE_SCRIPT), "printer.gcode.script") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_PRINT_CANCEL), "printer.print.cancel") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_EMERGENCY_STOP), "printer.emergency_stop") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_ESTOP), "estop") == 0);
    PS_CHECK(ps_intent_preset(0) != NULL && ps_intent_preset(9) == NULL);
    PS_CHECK(ps_intent_preset_index("PETG") == 1);
    PS_CHECK(ps_intent_preset_index("nope") == -1);
}

static void test_tier_intents(void) {
    ps_command_intent intent;
    setup();
    context.firmware = PS_FIRMWARE_KALICO;
    PS_CHECK(check_intent(ps_intent_set_spool(3)) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_set_spool(3);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_select_tool(1)) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_select_tool(1);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_bed_mesh_calibrate()) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_bed_mesh_calibrate();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_pid_calibrate(PS_HEATER_TOOLHEAD, 210.0f)) ==
             PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_pid_calibrate(PS_HEATER_TOOLHEAD, 210.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_mpc_calibrate(PS_HEATER_BED, 100.0f)) ==
             PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_mpc_calibrate(PS_HEATER_BED, 100.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_save_config()) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_save_config();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_power_toggle("printer_psu", true, false)) ==
             PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_power_toggle("printer_psu", true, false);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_update_component("klipper")) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_update_component("klipper");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_update_all()) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_update_all();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_update_refresh()) == PS_OK);
    PS_CHECK(ps_intent_needs_confirm(&intent, PS_PRINT_STANDBY));
    intent = ps_intent_update_refresh();
    PS_CHECK(!ps_intent_needs_confirm(&intent, PS_PRINT_PRINTING));

    context.firmware = PS_FIRMWARE_KLIPPER;
    PS_CHECK(check_intent(ps_intent_mpc_calibrate(PS_HEATER_BED, 100.0f)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_mpc_calibrate(PS_HEATER_CHAMBER, 60.0f)) == PS_ERR_UNSUPPORTED);
    context.firmware = PS_FIRMWARE_KALICO;

    {
        ps_command_intent zero = ps_intent_set_spool(0);
        PS_CHECK(check_intent(zero) == PS_ERR_CONFIRM_REQUIRED);
        zero.confirmed = true;
        PS_CHECK(check_intent(zero) == PS_OK);
    }
    PS_CHECK(check_intent(ps_intent_select_tool(8)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_pid_calibrate(PS_HEATER_CHAMBER, 40.0f)) ==
             PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_pid_calibrate(PS_HEATER_CHAMBER, 40.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_pid_calibrate(PS_HEATER_CHAMBER, 0.0f);
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent = ps_intent_pid_calibrate(PS_HEATER_CHAMBER, 80.1f);
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent = ps_intent_mpc_calibrate(PS_HEATER_CHAMBER, 80.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_pid_calibrate(PS_HEATER_TOOLHEAD, 0.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_pid_calibrate(PS_HEATER_BED, 121.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_power_toggle("", true, false)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_update_component("")) == PS_ERR_INVALID);
    {
        char overlong[PS_NAME_MAX + 8];
        memset(overlong, 'a', sizeof(overlong) - 1);
        overlong[sizeof(overlong) - 1] = '\0';
        PS_CHECK(check_intent(ps_intent_power_toggle(overlong, true, false)) == PS_ERR_INVALID);
        PS_CHECK(check_intent(ps_intent_update_component(overlong)) == PS_ERR_INVALID);
    }

    snap.state = PS_PRINT_PRINTING;
    PS_CHECK(check_intent(ps_intent_set_spool(3)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_select_tool(1)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_bed_mesh_calibrate()) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_pid_calibrate(PS_HEATER_TOOLHEAD, 210.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_save_config()) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_update_component("klipper")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_update_all()) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_update_refresh()) == PS_OK);
    PS_CHECK(check_intent(ps_intent_power_toggle("printer_psu", false, false)) == PS_ERR_INVALID);
    intent = ps_intent_power_toggle("printer_psu", false, true);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);

    setup();
    caps.flags = 0;
    PS_CHECK(check_intent(ps_intent_set_spool(3)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_select_tool(1)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_bed_mesh_calibrate()) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_power_toggle("printer_psu", true, false)) ==
             PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_update_component("klipper")) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_update_all()) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_update_refresh()) == PS_ERR_UNSUPPORTED);
    intent = ps_intent_pid_calibrate(PS_HEATER_CHAMBER, 40.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_save_config()) == PS_ERR_CONFIRM_REQUIRED);
}

static void test_tier_encoding(void) {
    ps_command_intent intent;
    setup();
    expect_text(ps_intent_set_spool(3), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SET_ACTIVE_SPOOL SPOOL_ID=3\"}");
    expect_text(ps_intent_select_tool(1), PS_CMD_GCODE_SCRIPT, "{\"script\":\"T1\"}");
    expect_text(ps_intent_bed_mesh_calibrate(), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"BED_MESH_CALIBRATE\"}");
    expect_text(ps_intent_pid_calibrate(PS_HEATER_TOOLHEAD, 210.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"PID_CALIBRATE HEATER=extruder TARGET=210.0\"}");
    expect_text(ps_intent_mpc_calibrate(PS_HEATER_BED, 100.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"MPC_CALIBRATE HEATER=heater_bed TARGET=100.0\"}");
    expect_text(ps_intent_save_config(), PS_CMD_GCODE_SCRIPT, "{\"script\":\"SAVE_CONFIG\"}");
    expect_text(ps_intent_power_toggle("printer_psu", true, false), PS_CMD_DEVICE_POWER,
                "{\"device\":\"printer_psu\",\"action\":\"on\"}");
    expect_text(ps_intent_power_toggle("lights", false, false), PS_CMD_DEVICE_POWER,
                "{\"device\":\"lights\",\"action\":\"off\"}");
    intent = ps_intent_update_component("klipper");
    expect_text(intent, PS_CMD_UPDATE_CLIENT, "{\"name\":\"klipper\"}");
    expect_text(ps_intent_update_all(), PS_CMD_UPDATE_ALL, "{}");
    expect_text(ps_intent_update_refresh(), PS_CMD_UPDATE_REFRESH, "{}");
    expect_text(ps_intent_pid_calibrate(PS_HEATER_CHAMBER, 40.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"PID_CALIBRATE HEATER=chamber TARGET=40.0\"}");
    expect_text(ps_intent_mpc_calibrate(PS_HEATER_CHAMBER, 60.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"MPC_CALIBRATE HEATER=chamber TARGET=60.0\"}");
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_UPDATE_CLIENT), "machine.update.client") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_UPDATE_ALL), "machine.update.all") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_UPDATE_REFRESH), "machine.update.refresh") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_DEVICE_POWER), "machine.device_power.device") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_UPDATE_COMPONENT), "update-component") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_UPDATE_ALL), "update-all") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_UPDATE_REFRESH), "update-refresh") == 0);
}

static void test_extended_intents(void) {
    ps_command_intent intent;
    setup();
    PS_CHECK(check_intent(ps_intent_queue_add("part.gcode")) == PS_OK);
    PS_CHECK(check_intent(ps_intent_gcode("M105")) == PS_OK);
    PS_CHECK(check_intent(ps_intent_input_shaper('X')) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_input_shaper('X');
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_probe_calibrate()) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_probe_calibrate();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_firmware_restart()) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_firmware_restart();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_host_reboot();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_host_shutdown();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_spool_load(0);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_spool_unload();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_screen_lock(true)) == PS_ERR_UNSUPPORTED);

    PS_CHECK(check_intent(ps_intent_input_shaper('Z')) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_gcode("")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_gcode("M105\n")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_exclude_object("")) == PS_ERR_INVALID);
    snap.state = PS_PRINT_PRINTING;
    PS_CHECK(check_intent(ps_intent_exclude_object("benchy.gcode")) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_exclude_object("benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_queue_add("part.gcode")) == PS_OK);
    intent = ps_intent_host_reboot();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_gcode("M105")) == PS_OK);

    setup();
    caps.flags = PS_CAP_VIRTUAL_SDCARD;
    PS_CHECK(check_intent(ps_intent_queue_add("part.gcode")) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_input_shaper('X')) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_probe_calibrate()) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_spool_load(0)) == PS_ERR_UNSUPPORTED);
    intent = ps_intent_print_start_ex("part.gcode", true, false, false);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
    intent = ps_intent_print_start_ex("part.gcode", false, true, false);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
    caps.flags |= PS_CAP_GCODE_MOVE;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_print_start_ex("part.gcode", false, false, true);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
}

static void test_select_tool_capabilities(void) {
    ps_command_intent intent;
    setup();
    caps.flags = PS_CAP_AFC;
    PS_CHECK(check_intent(ps_intent_select_tool(1)) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_select_tool(1);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_select_tool(8)) == PS_ERR_INVALID);
    expect_text(ps_intent_select_tool(1), PS_CMD_GCODE_SCRIPT, "{\"script\":\"T1\"}");

    setup();
    caps.flags = PS_CAP_MMU;
    intent = ps_intent_select_tool(1);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    expect_text(ps_intent_select_tool(1), PS_CMD_GCODE_SCRIPT, "{\"script\":\"T1\"}");

    setup();
    caps.flags = PS_CAP_MMU | PS_CAP_AFC;
    intent = ps_intent_select_tool(1);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);

    setup();
    caps.flags = 0;
    PS_CHECK(check_intent(ps_intent_select_tool(1)) == PS_ERR_UNSUPPORTED);
    intent = ps_intent_select_tool(1);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
}

static void test_extended_encoding(void) {
    setup();
    expect_text(ps_intent_queue_add("part.gcode"), PS_CMD_QUEUE_ADD,
                "{\"filenames\":[\"part.gcode\"]}");
    expect_text(ps_intent_gcode("M105"), PS_CMD_GCODE_SCRIPT, "{\"script\":\"M105\"}");
    expect_text(ps_intent_input_shaper('X'), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SHAPER_CALIBRATE AXIS=X\"}");
    expect_text(ps_intent_input_shaper('\0'), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SHAPER_CALIBRATE\"}");
    expect_text(ps_intent_probe_calibrate(), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"PROBE_CALIBRATE\"}");
    expect_text(ps_intent_firmware_restart(), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"FIRMWARE_RESTART\"}");
    expect_text(ps_intent_host_reboot(), PS_CMD_MACHINE_REBOOT, "{}");
    expect_text(ps_intent_host_shutdown(), PS_CMD_MACHINE_SHUTDOWN, "{}");
    expect_text(ps_intent_spool_load(3), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SET_ACTIVE_SPOOL SPOOL_ID=3\\nLOAD_FILAMENT\"}");
    expect_text(ps_intent_spool_load(0), PS_CMD_GCODE_SCRIPT, "{\"script\":\"LOAD_FILAMENT\"}");
    expect_text(ps_intent_spool_unload(), PS_CMD_GCODE_SCRIPT, "{\"script\":\"UNLOAD_FILAMENT\"}");
    expect_text(ps_intent_exclude_object("benchy.gcode"), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"EXCLUDE_OBJECT NAME=\\\"benchy.gcode\\\"\"}");
    expect_text(ps_intent_print_start_ex("a.gcode", true, true, false), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"G28\\nBED_MESH_CALIBRATE\\nSDCARD_PRINT_FILE "
                "FILENAME=\\\"a.gcode\\\"\"}");
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_QUEUE_ADD), "server.job_queue.post_job") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_MACHINE_REBOOT), "machine.reboot") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_MACHINE_SHUTDOWN), "machine.shutdown") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_GCODE), "gcode") == 0);
}

static void test_phase2_intents(void) {
    ps_command_intent intent;
    char long_path[PS_INTENT_PATH_MAX + 8];

    setup();
    context.firmware = PS_FIRMWARE_KALICO;
    PS_CHECK(check_intent(ps_intent_zoffset_abs(0.0f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_zoffset_abs(-1.25f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_zoffset_abs(5.0f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_zoffset_abs(5.01f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_zoffset_abs(NAN)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_zoffset_abs(INFINITY)) == PS_ERR_INVALID);
    caps.flags = 0;
    PS_CHECK(check_intent(ps_intent_zoffset_abs(0.0f)) == PS_ERR_UNSUPPORTED);

    setup();
    context.firmware = PS_FIRMWARE_UNKNOWN;
    PS_CHECK(check_intent(ps_intent_screws_tilt_calculate()) == PS_ERR_UNSUPPORTED);
    context.firmware = PS_FIRMWARE_KLIPPER;
    PS_CHECK(check_intent(ps_intent_screws_tilt_calculate()) == PS_ERR_CONFIRM_REQUIRED);
    intent = ps_intent_screws_tilt_calculate();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    context.firmware = PS_FIRMWARE_KALICO;
    PS_CHECK(check_intent(intent) == PS_OK);
    caps.flags &= ~PS_CAP_PROBE;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
    setup();
    context.firmware = PS_FIRMWARE_KLIPPER;
    snap.state = PS_PRINT_PRINTING;
    intent = ps_intent_screws_tilt_calculate();
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    snap.state = PS_PRINT_PAUSED;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);

    setup();
    context.firmware = PS_FIRMWARE_KALICO;
    intent = ps_intent_tune_all_heaters();
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent.data.tune_all.count = 1;
    intent.data.tune_all.jobs[0].target = PS_HEATER_TOOLHEAD;
    intent.data.tune_all.jobs[0].target_c = 210.0f;
    intent.data.tune_all.jobs[0].mpc = false;
    PS_CHECK(check_intent(intent) == PS_ERR_CONFIRM_REQUIRED);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent.data.tune_all.jobs[0].target_c = 300.1f;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent.data.tune_all.jobs[0].target_c = 210.0f;
    intent.data.tune_all.count = 5;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent.data.tune_all.count = 3;
    intent.data.tune_all.jobs[0] = (ps_tune_job){PS_HEATER_TOOLHEAD, 300.0f, false};
    intent.data.tune_all.jobs[1] = (ps_tune_job){PS_HEATER_BED, 100.0f, true};
    intent.data.tune_all.jobs[2] = (ps_tune_job){PS_HEATER_CHAMBER, 80.0f, false};
    PS_CHECK(check_intent(intent) == PS_OK);
    intent.data.tune_all.jobs[1].target_c = 120.1f;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent.data.tune_all.jobs[1].target_c = 100.0f;
    intent.data.tune_all.jobs[2].target_c = 80.1f;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent.data.tune_all.jobs[2].target_c = 60.0f;
    intent.data.tune_all.jobs[2].target = (ps_heater_target)99;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent.data.tune_all.jobs[2] = (ps_tune_job){PS_HEATER_CHAMBER, 60.0f, false};
    context.firmware = PS_FIRMWARE_KLIPPER;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
    context.firmware = PS_FIRMWARE_KALICO;
    caps.flags &= ~PS_CAP_MPC;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
    setup();
    context.firmware = PS_FIRMWARE_KALICO;
    intent = ps_intent_tune_all_heaters();
    intent.data.tune_all.count = 3;
    intent.data.tune_all.jobs[0] = (ps_tune_job){PS_HEATER_TOOLHEAD, 210.0f, false};
    intent.data.tune_all.jobs[1] = (ps_tune_job){PS_HEATER_BED, 100.0f, true};
    intent.data.tune_all.jobs[2] = (ps_tune_job){PS_HEATER_CHAMBER, 60.0f, false};
    intent.confirmed = true;
    caps.flags &= ~PS_CAP_HEATER_BED;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
    setup();
    context.firmware = PS_FIRMWARE_KALICO;
    intent = ps_intent_tune_all_heaters();
    intent.data.tune_all.count = 1;
    intent.data.tune_all.jobs[0] = (ps_tune_job){PS_HEATER_TOOLHEAD, 210.0f, false};
    intent.confirmed = true;
    snap.state = PS_PRINT_PRINTING;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    snap.state = PS_PRINT_PAUSED;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);

    setup();
    intent = ps_intent_file_delete("gcodes/benchy.gcode");
    PS_CHECK(check_intent(intent) == PS_ERR_CONFIRM_REQUIRED);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_file_delete("")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_delete("benchy.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_delete("usb/benchy.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_delete("gcodes/")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_delete("gcodes/../secret")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_delete("gcodes/sub/../x.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_delete("gcodes/bad\\name.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_delete("gcodes/bad\"name.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_delete("gcodes/bad\nname.gcode")) == PS_ERR_INVALID);
    memset(long_path, 'a', sizeof(long_path));
    memcpy(long_path, "gcodes/", 7);
    long_path[sizeof(long_path) - 1] = '\0';
    PS_CHECK(check_intent(ps_intent_file_delete(long_path)) == PS_ERR_INVALID);
    snap.state = PS_PRINT_PRINTING;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    snap.state = PS_PRINT_PAUSED;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    snap.state = PS_PRINT_COMPLETE;
    PS_CHECK(check_intent(intent) == PS_OK);
    snap.state = PS_PRINT_CANCELLED;
    PS_CHECK(check_intent(intent) == PS_OK);
    snap.state = PS_PRINT_ERROR;
    PS_CHECK(check_intent(intent) == PS_OK);
    snap.state = PS_PRINT_STANDBY;
    PS_CHECK(check_intent(intent) == PS_OK);
    snap.state = PS_PRINT_UNKNOWN;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    setup();
    context.session = PS_INTENT_READ_ONLY;
    intent = ps_intent_file_delete("gcodes/a.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_READ_ONLY);

    setup();
    PS_CHECK(check_intent(ps_intent_file_copy("usb/a.gcode", "gcodes/a.gcode")) == PS_OK);
    PS_CHECK(check_intent(ps_intent_file_copy("gcodes/a.gcode", "gcodes/b.gcode")) ==
             PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_copy("usb/a.gcode", "usb/b.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_copy("usb/../a.gcode", "gcodes/a.gcode")) ==
             PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_copy("usb/a.gcode", "gcodes/../b.gcode")) ==
             PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_copy("", "gcodes/a.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_copy("usb/a\nb.gcode", "gcodes/a.gcode")) ==
             PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_copy("usb/a\"b.gcode", "gcodes/a.gcode")) ==
             PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_copy("usb/a\\b.gcode", "gcodes/a.gcode")) ==
             PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_file_copy("usb/", "gcodes/a.gcode")) == PS_ERR_INVALID);
    memset(long_path, 'a', sizeof(long_path));
    memcpy(long_path, "usb/", 4);
    long_path[sizeof(long_path) - 1] = '\0';
    PS_CHECK(check_intent(ps_intent_file_copy(long_path, "gcodes/a.gcode")) == PS_ERR_INVALID);
    context.session = PS_INTENT_READ_ONLY;
    PS_CHECK(check_intent(ps_intent_file_copy("usb/a.gcode", "gcodes/a.gcode")) ==
             PS_ERR_READ_ONLY);

    setup();
    PS_CHECK(check_intent(ps_intent_spool_weight(1, 0.0f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_spool_weight(PS_INTENT_MAX_SPOOL_ID, 100000.0f)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_spool_weight(0, 100.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_spool_weight(0x80000000u, 100.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_spool_weight(2, -0.1f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_spool_weight(2, 100000.1f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_spool_weight(2, NAN)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_spool_weight(2, INFINITY)) == PS_ERR_INVALID);
    caps.flags &= ~PS_CAP_SPOOLMAN;
    PS_CHECK(check_intent(ps_intent_spool_weight(2, 100.0f)) == PS_ERR_UNSUPPORTED);
}

static void test_phase2_encoding(void) {
    ps_command_intent intent;
    setup();
    expect_text(ps_intent_zoffset_abs(-1.25f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SET_GCODE_OFFSET Z=-1.250\"}");
    expect_text(ps_intent_zoffset_abs(0.0f), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SET_GCODE_OFFSET Z=0.000\"}");
    expect_text(ps_intent_screws_tilt_calculate(), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SCREWS_TILT_CALCULATE\"}");
    intent = ps_intent_tune_all_heaters();
    intent.data.tune_all.count = 3;
    intent.data.tune_all.jobs[0] = (ps_tune_job){PS_HEATER_TOOLHEAD, 210.0f, false};
    intent.data.tune_all.jobs[1] = (ps_tune_job){PS_HEATER_BED, 100.0f, true};
    intent.data.tune_all.jobs[2] = (ps_tune_job){PS_HEATER_CHAMBER, 60.0f, false};
    expect_text(intent, PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"PID_CALIBRATE HEATER=extruder TARGET=210.0\\n"
                "MPC_CALIBRATE HEATER=heater_bed TARGET=100.0\\n"
                "PID_CALIBRATE HEATER=chamber TARGET=60.0\"}");
    expect_text(ps_intent_file_delete("gcodes/benchy.gcode"), PS_CMD_FILES_DELETE,
                "{\"path\":\"gcodes/benchy.gcode\"}");
    expect_text(ps_intent_file_copy("usb/a.gcode", "gcodes/a.gcode"), PS_CMD_FILES_COPY,
                "{\"source\":\"usb/a.gcode\",\"dest\":\"gcodes/a.gcode\"}");
    expect_text(ps_intent_file_delete("gcodes/a\"b.gcode"), PS_CMD_FILES_DELETE,
                "{\"path\":\"gcodes/a\\\"b.gcode\"}");
    expect_text(ps_intent_file_delete("gcodes/a\\b.gcode"), PS_CMD_FILES_DELETE,
                "{\"path\":\"gcodes/a\\\\b.gcode\"}");
    expect_text(ps_intent_spool_weight(3, 750.5f), PS_CMD_SPOOLMAN_PROXY,
                "{\"request_method\":\"PATCH\",\"path\":\"/v1/spool/3\","
                "\"body\":{\"remaining_weight\":750.5}}");
    expect_text(ps_intent_set_spool(0), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"SET_ACTIVE_SPOOL SPOOL_ID=0\"}");
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_FILES_DELETE), "server.files.delete_file") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_FILES_COPY), "server.files.copy") == 0);
    PS_CHECK(strcmp(ps_cmd_method_name(PS_CMD_SPOOLMAN_PROXY), "server.spoolman.proxy") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_SET_ZOFFSET_ABS), "set-zoffset-abs") == 0);
    PS_CHECK(
        strcmp(ps_intent_kind_name(PS_INTENT_SCREWS_TILT_CALCULATE), "screws-tilt-calculate") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_TUNE_ALL_HEATERS), "tune-all-heaters") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_FILE_DELETE), "file-delete") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_FILE_COPY), "file-copy") == 0);
    PS_CHECK(strcmp(ps_intent_kind_name(PS_INTENT_SPOOL_WEIGHT), "spool-weight") == 0);
}

int main(void) {
    test_valid_kinds();
    test_session_and_freshness();
    test_generation();
    test_capabilities();
    test_bounds();
    test_filenames();
    test_confirmation();
    test_print_state();
    test_encoding();
    test_tier_intents();
    test_tier_encoding();
    test_extended_intents();
    test_extended_encoding();
    test_select_tool_capabilities();
    test_phase2_intents();
    test_phase2_encoding();
    return ps_test_report("intent");
}
