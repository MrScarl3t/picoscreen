#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/ps_intent.h"
#include "core/ps_snapshot.h"
#include "net/ps_cmd.h"
#include "ps_test_util.h"

#include "test_intent_internal.h"

void test_phase2_intents(void) {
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
    snap.state = PS_PRINT_PRINTING;
    intent = ps_intent_tune_limit(PS_TUNE_PRESSURE_ADVANCE, 0.05f);
    PS_CHECK(check_intent(intent) == PS_OK);
    expect_text(intent, PS_CMD_GCODE_SCRIPT, "{\"script\":\"SET_PRESSURE_ADVANCE ADVANCE=0.05\"}");
    PS_CHECK(check_intent(ps_intent_tune_limit(PS_TUNE_PRESSURE_ADVANCE, -0.01f)) ==
             PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_tune_limit(PS_TUNE_ACCELERATION, 20001.0f)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_tune_limit(PS_TUNE_VELOCITY, NAN)) == PS_ERR_INVALID);
    PS_CHECK(check_intent(ps_intent_tune_limit((ps_tune_limit)99, 100.0f)) == PS_ERR_INVALID);
    caps.flags &= ~(uint32_t)PS_CAP_TOOLHEAD;
    PS_CHECK(check_intent(ps_intent_tune_limit(PS_TUNE_VELOCITY, 200.0f)) == PS_ERR_UNSUPPORTED);
    caps.flags = PS_CAP_INPUT_SHAPER;
    snap.state = PS_PRINT_STANDBY;
    PS_CHECK(check_intent(ps_intent_input_shaper('X')) == PS_ERR_UNSUPPORTED);
    caps.flags |= PS_CAP_RESONANCE_TESTER;
    PS_CHECK(check_intent(ps_intent_input_shaper('X')) == PS_ERR_CONFIRM_REQUIRED);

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
    caps.flags &= ~(uint32_t)PS_CAP_SCREWS_TILT;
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
    intent.data.tune_all.jobs[2] = (ps_tune_job){PS_HEATER_CHAMBER, PS_INTENT_MAX_CHAMBER_C, false};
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

    setup();
    context.firmware = PS_FIRMWARE_KALICO;
    context.session = PS_INTENT_OFFLINE;
    context.now_ms = 999999;
    gate.session_gen = 99;
    gate.accepted_gen = 999;
    setup();
    PS_CHECK(context.firmware == PS_FIRMWARE_UNKNOWN);
    PS_CHECK(context.session == PS_INTENT_CONTROL);
    PS_CHECK(context.now_ms == 1500);
    PS_CHECK(gate.session_gen == 7);
    PS_CHECK(gate.accepted_gen == 0);
    PS_CHECK(check_intent(ps_intent_mpc_calibrate(PS_HEATER_BED, 100.0f)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(check_intent(ps_intent_screws_tilt_calculate()) == PS_ERR_UNSUPPORTED);
    context.firmware = PS_FIRMWARE_KLIPPER;
    PS_CHECK(check_intent(ps_intent_screws_tilt_calculate()) == PS_ERR_CONFIRM_REQUIRED);
}

void test_phase2_encoding(void) {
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
