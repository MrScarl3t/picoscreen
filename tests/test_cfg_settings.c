#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config/ps_cfg.h"
#include "config/ps_printers.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"
#include "test_cfg_internal.h"

void test_new_settings_defaults(void) {
    ps_settings settings;
    char why[96];
    ps_settings_defaults(&settings);
    PS_CHECK(ps_settings_validate(&settings, why, sizeof(why)) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FONT) == 0);
    {
        char output[8192];
        size_t output_length = 0;
        PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
        PS_CHECK(strstr(output, "font: 0\n") != NULL);
    }
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_ESTOP_MODE) == 0);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FAULT_ATTENTION) == 1);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_TOUCH_LOCK_HOLD_MS) == 2000);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 1);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_BRIGHTNESS) == 25);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_CONTENT) == 0);
    PS_CHECK(ps_setting_get_bool(&settings, PS_SET_AMBIENT_PIXEL_SHIFT));
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_LOG_LEVEL) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MAINT_CARBON_H) == 148);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MAINT_NOZZLE_H) == 84);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MAINT_LUBE_H) == 240);
    PS_CHECK(ps_setting_find("maintenance", "carbon_filter_hours") == PS_SET_MAINT_CARBON_H);
    PS_CHECK(ps_setting_find("theme", "font") == PS_SET_FONT);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_ACTIVE_SHEET) == 0);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_SHEET_OFFSET_0) == -45);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_SHEET_OFFSET_1) == 0);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_SHEET_OFFSET_2) == -25);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_SHEET_OFFSET_3) == 30);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MPC_FAN_BREAKPOINTS) == 3);
    PS_CHECK(ps_setting_get_bool(&settings, PS_SET_MPC_AMBIENT_SENSOR));
    PS_CHECK(ps_setting_find("features", "active_sheet") == PS_SET_ACTIVE_SHEET);
    PS_CHECK(ps_setting_find("features", "sheet_offset_0") == PS_SET_SHEET_OFFSET_0);
    PS_CHECK(ps_setting_find("features", "mpc_fan_breakpoints") == PS_SET_MPC_FAN_BREAKPOINTS);
    PS_CHECK(ps_setting_find("features", "mpc_ambient_sensor") == PS_SET_MPC_AMBIENT_SENSOR);
}

void test_new_setting_aliases(void) {
    const char *named = "[theme]\nfont: condensed\n"
                        "[ui]\nestop_mode: safe\nfault_attention: pulses\n"
                        "[display]\nambient_mode: aod\nambient_brightness: 40\n"
                        "ambient_content: minimal\n";
    const char *legacy_false_true = "[display]\nambient_mode: false\nambient_content: true\n";
    const char *legacy_true_false = "[display]\nambient_mode: true\nambient_content: false\n";
    const char *legacy_on_off = "[display]\nambient_mode: off\nambient_content: on\n";
    const char *numeric = "[theme]\nfont: 3\n[ui]\nestop_mode: 2\nfault_attention: 3\n"
                          "[display]\nambient_mode: 0\nambient_content: 0\n";
    ps_settings settings;
    ps_cfg_error error;
    PS_CHECK(ps_cfg_parse(named, strlen(named), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FONT) == 4);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_ESTOP_MODE) == 1);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FAULT_ATTENTION) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_BRIGHTNESS) == 40);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_CONTENT) == 1);
    PS_CHECK(ps_cfg_parse(legacy_false_true, strlen(legacy_false_true), &settings, &error) ==
             PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 1);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_CONTENT) == 1);
    PS_CHECK(ps_cfg_parse(legacy_true_false, strlen(legacy_true_false), &settings, &error) ==
             PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_CONTENT) == 0);
    PS_CHECK(ps_cfg_parse(legacy_on_off, strlen(legacy_on_off), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 1);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_CONTENT) == 1);
    PS_CHECK(ps_cfg_parse(numeric, strlen(numeric), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FONT) == 3);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_ESTOP_MODE) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FAULT_ATTENTION) == 3);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 0);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_CONTENT) == 0);
    PS_CHECK(ps_setting_find("maintenance", "carbon_filter_hours") == PS_SET_MAINT_CARBON_H);
}

void test_text_value_mapping(void) {
    const char *values = "[theme]\nfont: mono\n"
                         "[ui]\nestop_mode: hard\nfault_attention: glow\nlog_level: warn\n"
                         "[display]\nambient_mode: always_awake\n";
    const char *pulses = "[ui]\nfault_attention: 3pulses\n[display]\nambient_mode: always_on\n";
    const char *underscore = "[ui]\nfault_attention: 3_pulses\n[display]\nambient_mode: info\n";
    const char *awake = "[display]\nambient_mode: awake\n";
    const char *black = "[display]\nambient_mode: black\n";
    const char *aod = "[display]\nambient_mode: aod\n";
    ps_settings settings;
    ps_cfg_error error;
    PS_CHECK(ps_cfg_parse(values, strlen(values), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FONT) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_ESTOP_MODE) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FAULT_ATTENTION) == 3);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_LOG_LEVEL) == 3);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 0);
    PS_CHECK(ps_cfg_parse(pulses, strlen(pulses), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FAULT_ATTENTION) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 2);
    PS_CHECK(ps_cfg_parse(underscore, strlen(underscore), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_FAULT_ATTENTION) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 2);
    PS_CHECK(ps_cfg_parse(awake, strlen(awake), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 0);
    PS_CHECK(ps_cfg_parse(black, strlen(black), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 1);
    PS_CHECK(ps_cfg_parse(aod, strlen(aod), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_AMBIENT_MODE) == 2);
}

void test_maintenance_roundtrip(void) {
    const char *text = "[maintenance]\n"
                       "carbon_filter_hours: 12\n"
                       "nozzle_inspection_hours: 34\n"
                       "motion_lubrication_hours: 56\n";
    ps_settings first;
    ps_settings second;
    ps_cfg_error error;
    char output[8192];
    size_t output_length = 0;
    PS_CHECK(ps_cfg_parse(text, strlen(text), &first, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_MAINT_CARBON_H) == 12);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_MAINT_NOZZLE_H) == 34);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_MAINT_LUBE_H) == 56);
    PS_CHECK(ps_cfg_write(&first, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "[maintenance]") != NULL);
    PS_CHECK(strstr(output, "carbon_filter_hours: 12") != NULL);
    PS_CHECK(strstr(output, "nozzle_inspection_hours: 34") != NULL);
    PS_CHECK(strstr(output, "motion_lubrication_hours: 56") != NULL);
    PS_CHECK(ps_cfg_parse(output, output_length, &second, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&second, PS_SET_MAINT_CARBON_H) == 12);
    PS_CHECK(ps_setting_get_int(&second, PS_SET_MAINT_NOZZLE_H) == 34);
    PS_CHECK(ps_setting_get_int(&second, PS_SET_MAINT_LUBE_H) == 56);
}

void test_first_run_complete(void) {
    const char *enabled = "[ui]\nfirst_run_complete: true\n";
    const char *disabled = "[ui]\nfirst_run_complete: false\n";
    ps_settings settings;
    ps_cfg_error error;
    char output[8192];
    size_t output_length = 0;
    ps_settings_defaults(&settings);
    PS_CHECK(!ps_setting_get_bool(&settings, PS_SET_FIRST_RUN_COMPLETE));
    PS_CHECK(ps_cfg_parse(enabled, strlen(enabled), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_bool(&settings, PS_SET_FIRST_RUN_COMPLETE));
    PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "first_run_complete: true") != NULL);
    PS_CHECK(ps_cfg_parse(disabled, strlen(disabled), &settings, &error) == PS_OK);
    PS_CHECK(!ps_setting_get_bool(&settings, PS_SET_FIRST_RUN_COMPLETE));
    PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "first_run_complete: false") != NULL);
    PS_CHECK(ps_cfg_parse(output, output_length, &settings, &error) == PS_OK);
    PS_CHECK(!ps_setting_get_bool(&settings, PS_SET_FIRST_RUN_COMPLETE));
    expect_invalid("[ui]\nfirst_run_complete: maybe\n", "first_run_complete");
}

void test_dev_mode(void) {
    const char *enabled = "[ui]\ndev: true\n";
    const char *disabled = "[ui]\ndev: false\n";
    ps_settings settings;
    ps_cfg_error error;
    char output[8192];
    size_t output_length = 0;
    ps_settings_defaults(&settings);
    PS_CHECK(!ps_setting_get_bool(&settings, PS_SET_DEV_MODE));
    PS_CHECK(ps_setting_find("ui", "dev") == PS_SET_DEV_MODE);
    PS_CHECK(ps_cfg_parse(enabled, strlen(enabled), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_bool(&settings, PS_SET_DEV_MODE));
    PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "dev: true") != NULL);
    PS_CHECK(ps_cfg_parse(output, output_length, &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_bool(&settings, PS_SET_DEV_MODE));
    PS_CHECK(ps_cfg_parse(disabled, strlen(disabled), &settings, &error) == PS_OK);
    PS_CHECK(!ps_setting_get_bool(&settings, PS_SET_DEV_MODE));
    PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "dev: false") != NULL);
    PS_CHECK(ps_cfg_parse(output, output_length, &settings, &error) == PS_OK);
    PS_CHECK(!ps_setting_get_bool(&settings, PS_SET_DEV_MODE));
    expect_invalid("[ui]\ndev: maybe\n", "dev");
}

void test_setting_registry_classification(void) {
    static const ps_setting_id disabled[] = {
        PS_SET_LIGHT_COUNT,     PS_SET_LOG_LEVEL,     PS_SET_TOUCH_BEEP,      PS_SET_BED_MESH_3D,
        PS_SET_SHAPER_GRAPH,    PS_SET_POLL_RATE_HZ,  PS_SET_LOW_POWER_POLL,  PS_SET_GCODE_PREVIEW,
        PS_SET_HOST_STATS,      PS_SET_PRINT_HISTORY, PS_SET_CONSOLE_HISTORY, PS_SET_SCREENSAVER,
        PS_SET_CHANGED_ONLY,    PS_SET_CONSOLE_LIMIT, PS_SET_DEBUG_OVERLAY,   PS_SET_TOUCH_TARGETS,
        PS_SET_AMBIENT_CONTENT,
    };
    for (int32_t id = 0; id < PS_SET_COUNT; id++) {
        const ps_setting_meta *meta = ps_setting_meta_at((ps_setting_id)id);
        ps_setting_status status = ps_setting_status_at((ps_setting_id)id);
        bool expect_disabled = false;
        PS_CHECK(meta != NULL && (int32_t)meta->id == id && meta->key[0] != '\0');
        for (size_t i = 0; i < sizeof(disabled) / sizeof(disabled[0]); i++) {
            if ((int32_t)disabled[i] == id)
                expect_disabled = true;
        }
        PS_CHECK(status ==
                 (expect_disabled ? PS_SETTING_STATUS_DISABLED : PS_SETTING_STATUS_SUPPORTED));
    }
    {
        const char *legacy = "[features]\npoll_rate_hz: 4\n";
        ps_settings settings;
        ps_cfg_error error;
        char why[96];
        ps_settings_defaults(&settings);
        PS_CHECK(ps_cfg_parse(legacy, strlen(legacy), &settings, &error) == PS_OK);
        PS_CHECK(ps_setting_get_int(&settings, PS_SET_POLL_RATE_HZ) == 4);
        PS_CHECK(ps_settings_validate(&settings, why, sizeof(why)) == PS_OK);
    }
    PS_CHECK(ps_setting_status_at(PS_SET_COUNT) == PS_SETTING_STATUS_COUNT);
    PS_CHECK(ps_setting_status_at((ps_setting_id)-1) == PS_SETTING_STATUS_COUNT);
}
