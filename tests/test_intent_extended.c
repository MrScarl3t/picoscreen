#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/ps_intent.h"
#include "core/ps_snapshot.h"
#include "net/ps_cmd.h"
#include "ps_test_util.h"

#include "test_intent_internal.h"

void test_tier_intents(void) {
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
    intent = ps_intent_mpc_calibrate(PS_HEATER_CHAMBER, PS_INTENT_MAX_CHAMBER_C);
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

void test_tier_encoding(void) {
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

void test_extended_intents(void) {
    ps_command_intent intent;
    setup();
    PS_CHECK(check_intent(ps_intent_queue_add("part.gcode")) == PS_OK);
    PS_CHECK(check_intent(ps_intent_queue_add("sub/part.gcode")) == PS_OK);
    PS_CHECK(check_intent(ps_intent_queue_add("usb/USB_Benchy.gcode")) == PS_OK);
    PS_CHECK(check_intent(ps_intent_queue_add("sub/../part.gcode")) == PS_ERR_INVALID);
    intent = ps_intent_print_start_ex("sub/part.gcode", false, false, false);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
    intent = ps_intent_print_start_ex("usb/USB_Benchy.gcode", false, false, false);
    intent.confirmed = true;
    PS_CHECK(check_intent(intent) == PS_OK);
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
    PS_CHECK(check_intent(ps_intent_gcode("STATUS")) == PS_ERR_INVALID);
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

void test_select_tool_capabilities(void) {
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

void test_extended_encoding(void) {
    setup();
    expect_text(ps_intent_make(PS_INTENT_QUEUE_CLEAR), PS_CMD_QUEUE_CLEAR, "{\"all\":true}");
    expect_text(ps_intent_queue_add("sub/part.gcode"), PS_CMD_QUEUE_ADD,
                "{\"filenames\":[\"sub/part.gcode\"]}");
    expect_text(ps_intent_queue_add("usb/USB_Benchy.gcode"), PS_CMD_QUEUE_ADD,
                "{\"filenames\":[\"usb/USB_Benchy.gcode\"]}");
    expect_text(ps_intent_print_start_ex("sub/part.gcode", true, false, false), PS_CMD_GCODE_SCRIPT,
                "{\"script\":\"BED_MESH_CALIBRATE\\nSDCARD_PRINT_FILE "
                "FILENAME=\\\"sub/part.gcode\\\"\"}");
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
