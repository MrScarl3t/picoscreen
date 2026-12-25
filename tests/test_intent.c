#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/ps_intent.h"
#include "core/ps_snapshot.h"
#include "net/ps_cmd.h"
#include "ps_test_util.h"
#include "test_intent_internal.h"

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
    PS_CHECK(check_intent(ps_intent_extrude(0, -5.0f, 5.0f)) == PS_ERR_INVALID);
    intent = ps_intent_extrude(0, 5.0f, 5.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_extrude(0, -5.0f, 5.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_extrude(0, 5.0f, 0.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    intent = ps_intent_extrude(1, 5.0f, 5.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_UNSUPPORTED);
    snap.hotend.current_c = PS_INTENT_MIN_EXTRUDE_C - 0.1f;
    PS_CHECK(check_intent(ps_intent_extrude(0, 5.0f, 5.0f)) == PS_ERR_INVALID);
    intent = ps_intent_extrude(0, 5.0f, 5.0f);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    snap.hotend.current_c = PS_INTENT_MIN_EXTRUDE_C;
    PS_CHECK(check_intent(ps_intent_extrude(0, 5.0f, 5.0f)) == PS_OK);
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
    char long_path[PS_INTENT_PATH_MAX + 8];
    ps_command_intent intent;
    setup();
    intent = ps_intent_print_start("benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_print_start("sub/benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_print_start("a/b/benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_print_start("gcodes/benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(strcmp(intent.data.print_start.filename, "benchy.gcode") == 0);
    intent = ps_intent_print_start("usb/USB_Benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(strcmp(intent.data.print_start.filename, "usb/USB_Benchy.gcode") == 0);
    intent = ps_intent_print_start("usb/sub/USB_Benchy.gcode");
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    PS_CHECK(check_intent(ps_intent_queue_add("sub/part.gcode")) == PS_OK);
    PS_CHECK(check_intent(ps_intent_queue_add("usb/USB_Benchy.gcode")) == PS_OK);
    PS_CHECK(check_intent(ps_intent_print_start("../secret.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("/abs/benchy.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("sub\\benchy.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("bad\tname.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("a\"b.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("a'b.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("a:b.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("sub//benchy.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("sub/")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("usb/")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("usb")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("gcodes")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("usb/../x.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_print_start("./benchy.gcode")) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_queue_add("sub/../x.gcode")) == PS_ERR_INVALID);
    memset(name, 'a', sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    PS_CHECK(check_intent(ps_intent_print_start(name)) == PS_ERR_INVALID);
    name[PS_FILENAME_MAX - 1] = '\0';
    PS_CHECK(check_intent(ps_intent_print_start(name)) == PS_ERR_CONFIRM_REQUIRED);
    memset(long_path, 'a', sizeof(long_path));
    memcpy(long_path, "usb/", 4);
    long_path[PS_INTENT_PATH_MAX - 1] = '\0';
    PS_CHECK(check_intent(ps_intent_queue_add(long_path)) == PS_OK);
    long_path[PS_INTENT_PATH_MAX - 1] = 'a';
    long_path[PS_INTENT_PATH_MAX] = '\0';
    PS_CHECK(check_intent(ps_intent_queue_add(long_path)) == PS_ERR_INVALID);
}

static void test_intent_string_capacity(void) {
    setup();
    ps_command_intent power = ps_intent_power_toggle("printer_psu", true, false);
    memset(power.data.power.device, 'a', sizeof(power.data.power.device));
    PS_CHECK(check_intent(power) == PS_ERR_INVALID);

    ps_command_intent file = ps_intent_file_delete("gcodes/test.gcode");
    memset(file.data.file_delete.path + sizeof("gcodes/") - 1, 'a',
           sizeof(file.data.file_delete.path) - (sizeof("gcodes/") - 1));
    PS_CHECK(check_intent(file) == PS_ERR_INVALID);

    ps_command_intent gcode = ps_intent_gcode("STATUS");
    memset(gcode.data.gcode.text, 'A', sizeof(gcode.data.gcode.text));
    PS_CHECK(check_intent(gcode) == PS_ERR_INVALID);

    PS_CHECK(check_intent(ps_intent_print_start("part..v2.gcode")) == PS_ERR_CONFIRM_REQUIRED);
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
    expect_text(
        ps_intent_preheat(0), PS_CMD_GCODE_SCRIPT,
        "{\"script\":\"SET_HEATER_TEMPERATURE HEATER=extruder TARGET=205.0\\nM140 S60.0\"}");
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
    expect_text(ps_intent_print_start("sub/benchy.gcode"), PS_CMD_PRINT_START,
                "{\"filename\":\"sub/benchy.gcode\"}");
    expect_text(ps_intent_print_start("usb/USB_Benchy.gcode"), PS_CMD_PRINT_START,
                "{\"filename\":\"usb/USB_Benchy.gcode\"}");
    expect_text(ps_intent_print_start("gcodes/sub/benchy.gcode"), PS_CMD_PRINT_START,
                "{\"filename\":\"sub/benchy.gcode\"}");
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

static void test_adaptive_preheat(void) {
    setup();
    const char heaters[][PS_OBJECT_NAME_MAX] = {"extruder", "extruder1", "extruder2", "extruder3",
                                                "extruder_stepper extruder4"};
    const char *const scripts[] = {
        "{\"script\":\"SET_HEATER_TEMPERATURE HEATER=extruder TARGET=205.0\"}",
        "{\"script\":\"SET_HEATER_TEMPERATURE HEATER=extruder1 TARGET=205.0\"}",
        "{\"script\":\"SET_HEATER_TEMPERATURE HEATER=extruder2 TARGET=205.0\"}",
        "{\"script\":\"SET_HEATER_TEMPERATURE HEATER=extruder3 TARGET=205.0\"}",
    };
    memcpy(caps.objects, heaters, sizeof(heaters));
    caps.object_count = sizeof(heaters) / sizeof(heaters[0]);
    caps.flags = PS_CAP_EXTRUDER;
    for (uint8_t tool = 0; tool < PS_PREHEAT_TOOL_COUNT; tool++) {
        ps_command_intent intent = ps_intent_preheat_tool(0, tool, tool != 0);
        PS_CHECK(check_intent(intent) == PS_OK);
        expect_text(intent, PS_CMD_GCODE_SCRIPT, scripts[tool]);
    }

    PS_CHECK(check_intent(ps_intent_preheat(0)) == PS_ERR_UNSUPPORTED);
    caps.flags |= PS_CAP_HEATER_BED;
    PS_CHECK(check_intent(ps_intent_preheat(0)) == PS_OK);
    PS_CHECK(check_intent(ps_intent_preheat_tool(UINT8_MAX, 0, true)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_preheat_tool(0, PS_PREHEAT_TOOL_COUNT, false)) ==
             PS_ERR_INVALID);

    ps_command_intent intent = ps_intent_preheat_tool(1, 3, false);
    intent.data.preheat.heat_bed = true;
    PS_CHECK(check_intent(intent) == PS_ERR_INVALID);
    ps_cmd_method method;
    char buffer[PS_CMD_PARAMS_MAX];
    size_t length = 0;
    PS_CHECK(ps_cmd_encode(&intent, &caps, &method, buffer, sizeof(buffer), &length) ==
             PS_ERR_INVALID);

    strcpy(caps.objects[2], "extruder_stepper extruder2");
    PS_CHECK(check_intent(ps_intent_preheat_tool(0, 2, false)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_preheat_tool(0, 3, false)) == PS_OK);
}

void teardown(void);

int main(void) {
    test_valid_kinds();
    test_session_and_freshness();
    test_generation();
    test_capabilities();
    test_bounds();
    test_filenames();
    test_intent_string_capacity();
    test_confirmation();
    test_print_state();
    test_encoding();
    test_adaptive_preheat();
    test_tier_intents();
    test_tier_encoding();
    test_extended_intents();
    test_extended_encoding();
    test_select_tool_capabilities();
    test_phase2_intents();
    test_phase2_encoding();
    teardown();
    return ps_test_report("intent");
}
