#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config/ps_cfg.h"
#include "config/ps_printers.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"

static size_t count_substring(const char *text, const char *needle) {
    size_t count = 0;
    size_t length = strlen(needle);
    const char *cursor = text;
    while ((cursor = strstr(cursor, needle)) != NULL) {
        count++;
        cursor += length;
    }
    return count;
}

static void test_registry(void) {
    const ps_setting_meta *meta = ps_setting_meta_at(PS_SET_THEME_MODE);
    PS_CHECK(meta != NULL && strcmp(meta->key, "theme_mode") == 0);
    PS_CHECK(strcmp(meta->alias, "mode") == 0);
    PS_CHECK(ps_setting_find("theme", "mode") == PS_SET_THEME_MODE);
    PS_CHECK(ps_setting_find("theme", "theme_mode") == PS_SET_THEME_MODE);
    PS_CHECK(ps_setting_find("home", "theme_mode") == PS_SET_COUNT);
    PS_CHECK(ps_module_find("modules", "mesh") == PS_MODULE_MESH);
    PS_CHECK(ps_module_find("features", "camera") == PS_MODULE_CAMERA);
    PS_CHECK(ps_module_find("home", "camera") == PS_MODULE_COUNT);
    PS_CHECK(ps_module_find("features", "job_queue") == PS_MODULE_JOB_QUEUE);
    PS_CHECK(ps_module_find("modules", "job_queue") == PS_MODULE_JOB_QUEUE);
    PS_CHECK(ps_setting_find("features", "job_queue") == PS_SET_COUNT);
}

static void test_defaults(void) {
    ps_settings settings;
    char why[96];
    ps_settings_defaults(&settings);
    PS_CHECK(ps_settings_validate(&settings, why, sizeof(why)) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_THEME_MODE) == 0);
    PS_CHECK(ps_setting_get_color(&settings, PS_SET_SEED_COLOR) == 0x3B82F6u);
    PS_CHECK(strcmp(ps_setting_get_string(&settings, PS_SET_MOONRAKER_URL),
                    "http://127.0.0.1:7125") == 0);
    PS_CHECK(ps_module_enabled(&settings, PS_MODULE_MESH));
    PS_CHECK(!ps_module_enabled(&settings, PS_MODULE_CAMERA));
    PS_CHECK(ps_setting_set_string(&settings, PS_SET_LANGUAGE, " bad") == PS_ERR_INVALID);
    PS_CHECK(ps_setting_set_string(&settings, PS_SET_LANGUAGE, "\"bad\"") == PS_ERR_INVALID);
}

static void test_parse_aliases_and_modules(void) {
    const char *text = "# legacy import\n"
                       "[theme]\n"
                       "mode: dark\n"
                       "motion_level: essential\n"
                       "seed_color: #A1B2C3\n"
                       "[ui]\n"
                       "performance_profile: balanced\n"
                       "touch_lock_hold_ms = 900\n"
                       "[connection]\n"
                       "retry_delay_s: 12\n"
                       "[macros]\n"
                       "shortcuts = CLEAN_NOZZLE\n"
                       "[features]\n"
                       "camera: true\n"
                       "spoolman: true\n"
                       "[modules]\n"
                       "mesh: false\n";
    ps_settings settings;
    ps_cfg_error error;
    PS_CHECK(ps_cfg_parse(text, strlen(text), &settings, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_THEME_MODE) == 2);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MOTION_LEVEL) == 1);
    PS_CHECK(ps_setting_get_color(&settings, PS_SET_SEED_COLOR) == 0xA1B2C3u);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_PROFILE) == 1);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_NETWORK_TIMEOUT) == 12);
    PS_CHECK(strcmp(ps_setting_get_string(&settings, PS_SET_MACROS), "CLEAN_NOZZLE") == 0);
    PS_CHECK(ps_module_enabled(&settings, PS_MODULE_CAMERA));
    PS_CHECK(ps_module_enabled(&settings, PS_MODULE_SPOOLMAN));
    PS_CHECK(!ps_module_enabled(&settings, PS_MODULE_MESH));
}

static void test_job_queue_alias_and_roundtrip(void) {
    const char *disabled = "[features]\njob_queue: false\n";
    const char *enabled = "[modules]\njob_queue: true\n";
    const char *conflict = "[features]\njob_queue: false\n[modules]\njob_queue: true\n";
    ps_settings settings;
    ps_settings reparsed;
    ps_cfg_error error;
    char output[8192];
    size_t output_length = 0;
    PS_CHECK(ps_cfg_parse(disabled, strlen(disabled), &settings, &error) == PS_OK);
    PS_CHECK(!ps_module_enabled(&settings, PS_MODULE_JOB_QUEUE));
    PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(count_substring(output, "job_queue") == 1);
    PS_CHECK(strstr(output, "job_queue: false") != NULL);
    PS_CHECK(ps_cfg_parse(output, output_length, &reparsed, &error) == PS_OK);
    PS_CHECK(!ps_module_enabled(&reparsed, PS_MODULE_JOB_QUEUE));
    PS_CHECK(ps_cfg_parse(enabled, strlen(enabled), &settings, &error) == PS_OK);
    PS_CHECK(ps_module_enabled(&settings, PS_MODULE_JOB_QUEUE));
    PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(count_substring(output, "job_queue") == 1);
    PS_CHECK(strstr(output, "job_queue: true") != NULL);
    PS_CHECK(ps_cfg_parse(output, output_length, &reparsed, &error) == PS_OK);
    PS_CHECK(ps_module_enabled(&reparsed, PS_MODULE_JOB_QUEUE));
    PS_CHECK(ps_cfg_parse(conflict, strlen(conflict), &settings, &error) == PS_ERR_INVALID);
    PS_CHECK(strcmp(error.key, "job_queue") == 0);
}

static void test_roundtrip(void) {
    ps_settings first;
    ps_settings second;
    char output[8192];
    char again[8192];
    size_t first_length = 0;
    size_t second_length = 0;
    ps_cfg_error error;
    ps_settings_defaults(&first);
    PS_CHECK(ps_setting_set_int(&first, PS_SET_THEME_MODE, 1) == PS_OK);
    PS_CHECK(ps_setting_set_bool(&first, PS_SET_TOUCH_BEEP, true) == PS_OK);
    PS_CHECK(ps_setting_set_string(&first, PS_SET_LANGUAGE, "nl") == PS_OK);
    PS_CHECK(ps_setting_set_int(&first, PS_SET_FONT, 3) == PS_OK);
    PS_CHECK(ps_setting_set_int(&first, PS_SET_ESTOP_MODE, 2) == PS_OK);
    PS_CHECK(ps_setting_set_int(&first, PS_SET_FAULT_ATTENTION, 3) == PS_OK);
    PS_CHECK(ps_setting_set_int(&first, PS_SET_AMBIENT_MODE, 0) == PS_OK);
    PS_CHECK(ps_setting_set_int(&first, PS_SET_NETWORK_TIMEOUT, 12) == PS_OK);
    PS_CHECK(ps_setting_set_int(&first, PS_SET_LOG_LEVEL, 3) == PS_OK);
    PS_CHECK(ps_module_set(&first, PS_MODULE_CAMERA, true) == PS_OK);
    PS_CHECK(ps_cfg_write(&first, output, sizeof(output), &first_length) == PS_OK);
    PS_CHECK(strstr(output, "font: 3") != NULL);
    PS_CHECK(ps_cfg_parse(output, first_length, &second, &error) == PS_OK);
    PS_CHECK(ps_cfg_write(&second, again, sizeof(again), &second_length) == PS_OK);
    PS_CHECK(first_length == second_length);
    PS_CHECK(strcmp(output, again) == 0);
    PS_CHECK(memcmp(first.values, second.values, sizeof(first.values)) == 0);
    PS_CHECK(first.modules == second.modules);
}

static void test_invalid_reason(void) {
    const char *range = "[features]\npoll_rate_hz: 0\n";
    const char *rotation = "[ui]\ndisplay_rotate: 45\n";
    ps_settings settings;
    ps_cfg_error error;
    PS_CHECK(ps_cfg_parse(range, strlen(range), &settings, &error) == PS_ERR_INVALID);
    PS_CHECK(error.message != NULL);
    PS_CHECK(strcmp(error.message, "validation failed") != 0);
    PS_CHECK(strcmp(error.message, "integer is out of range") == 0);
    PS_CHECK(ps_cfg_parse(rotation, strlen(rotation), &settings, &error) == PS_ERR_INVALID);
    PS_CHECK(error.message != NULL);
    PS_CHECK(strcmp(error.message, "validation failed") != 0);
    PS_CHECK(strcmp(error.message, "integer is not an allowed value") == 0);
}

static void test_save(void) {
    char directory[] = "/tmp/pscfgXXXXXX";
    char path[256];
    char temporary[264];
    char long_path[256];
    char text[8192];
    size_t length = 0;
    FILE *file;
    ps_settings settings;
    ps_settings loaded;
    ps_cfg_error error;
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(path, sizeof(path), "%s/picoscreen.cfg", directory);
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    ps_settings_defaults(&settings);
    PS_CHECK(ps_setting_set_int(&settings, PS_SET_THEME_MODE, 2) == PS_OK);
    PS_CHECK(ps_setting_set_color(&settings, PS_SET_SEED_COLOR, 0x112233u) == PS_OK);
    PS_CHECK(ps_setting_set_int(&settings, PS_SET_DISPLAY_ROTATE, 90) == PS_OK);
    PS_CHECK(ps_setting_set_int(&settings, PS_SET_BACKLIGHT, 42) == PS_OK);
    PS_CHECK(ps_setting_set_int(&settings, PS_SET_AUTO_SLEEP, 300) == PS_OK);
    PS_CHECK(ps_module_set(&settings, PS_MODULE_JOB_QUEUE, false) == PS_OK);
    PS_CHECK(ps_cfg_save(path, &settings) == PS_OK);
    PS_CHECK(access(temporary, F_OK) != 0);
    file = fopen(path, "rb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        length = fread(text, 1, sizeof(text) - 1, file);
        text[length] = '\0';
        fclose(file);
        PS_CHECK(ps_cfg_parse(text, length, &loaded, &error) == PS_OK);
        PS_CHECK(ps_setting_get_int(&loaded, PS_SET_THEME_MODE) == 2);
        PS_CHECK(ps_setting_get_color(&loaded, PS_SET_SEED_COLOR) == 0x112233u);
        PS_CHECK(ps_setting_get_int(&loaded, PS_SET_DISPLAY_ROTATE) == 90);
        PS_CHECK(ps_setting_get_int(&loaded, PS_SET_BACKLIGHT) == 42);
        PS_CHECK(ps_setting_get_int(&loaded, PS_SET_AUTO_SLEEP) == 300);
        PS_CHECK(!ps_module_enabled(&loaded, PS_MODULE_JOB_QUEUE));
        PS_CHECK(count_substring(text, "job_queue") == 1);
    }
    PS_CHECK(ps_cfg_save(NULL, &settings) == PS_ERR_INVALID);
    PS_CHECK(ps_cfg_save("", &settings) == PS_ERR_INVALID);
    PS_CHECK(ps_cfg_save(path, NULL) == PS_ERR_INVALID);
    memset(long_path, 'a', sizeof(long_path) - 1);
    long_path[sizeof(long_path) - 1] = '\0';
    PS_CHECK(ps_cfg_save(long_path, &settings) == PS_ERR_INVALID);
    (void)unlink(temporary);
    (void)unlink(path);
    (void)rmdir(directory);
}

static void expect_invalid(const char *text, const char *key) {
    ps_settings settings;
    ps_cfg_error error;
    PS_CHECK(ps_cfg_parse(text, strlen(text), &settings, &error) == PS_ERR_INVALID);
    if (key != NULL) {
        PS_CHECK(strcmp(error.key, key) == 0);
    }
}

static void test_invalid(void) {
    expect_invalid("[theme]\nmode: 1\nmode: 2\n", "mode");
    expect_invalid("[theme]\nunknown: 1\n", "unknown");
    expect_invalid("[theme]\ntouch_beep: maybe\n", "touch_beep");
    expect_invalid("[ui]\ndisplay_rotate: 45\n", "display_rotate");
    expect_invalid("[features]\npoll_rate_hz: 0\n", "poll_rate_hz");
    expect_invalid("[modules]\ncamera: yes\n", "camera");
    expect_invalid("[missing]\nfoo: 1\n", "missing");
    expect_invalid("theme_mode: 1\n", NULL);
    expect_invalid("[theme]\nmode 1\n", NULL);
    expect_invalid("[theme\nmode: 1\n", NULL);
    expect_invalid("[theme]\nmode: 1\n[features]\ncamera: true\n[modules]\ncamera: false\n",
                   "camera");
    expect_invalid("[ui]\nlanguage: bad\tvalue\n", "language");
    expect_invalid("[ui]\nlanguage: bad\rvalue\n", "language");
}

static void test_new_settings_defaults(void) {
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

static void test_new_setting_aliases(void) {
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

static void test_text_value_mapping(void) {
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

static void test_maintenance_roundtrip(void) {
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

static void test_first_run_complete(void) {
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

static void test_dev_mode(void) {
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

static void test_touch_calibration_roundtrip(void) {
    const char *text = "[touch]\n"
                       "min_x: 120\n"
                       "max_x: 3800\n"
                       "min_y: 200\n"
                       "max_y: 3900\n";
    ps_settings first;
    ps_settings second;
    ps_cfg_error error;
    char output[8192];
    char example[8192];
    size_t output_length = 0;
    size_t example_length = 0;
    FILE *file;
    ps_settings_defaults(&first);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_TOUCH_MIN_X) == 0);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_TOUCH_MAX_X) == 0);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_TOUCH_MIN_Y) == 0);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_TOUCH_MAX_Y) == 0);
    PS_CHECK(ps_setting_find("touch", "min_x") == PS_SET_TOUCH_MIN_X);
    PS_CHECK(ps_setting_find("touch", "max_x") == PS_SET_TOUCH_MAX_X);
    PS_CHECK(ps_setting_find("touch", "min_y") == PS_SET_TOUCH_MIN_Y);
    PS_CHECK(ps_setting_find("touch", "max_y") == PS_SET_TOUCH_MAX_Y);
    PS_CHECK(ps_cfg_parse(text, strlen(text), &first, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_TOUCH_MIN_X) == 120);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_TOUCH_MAX_X) == 3800);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_TOUCH_MIN_Y) == 200);
    PS_CHECK(ps_setting_get_int(&first, PS_SET_TOUCH_MAX_Y) == 3900);
    PS_CHECK(ps_cfg_write(&first, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "[touch]") != NULL);
    PS_CHECK(strstr(output, "min_x: 120") != NULL);
    PS_CHECK(strstr(output, "max_x: 3800") != NULL);
    PS_CHECK(strstr(output, "min_y: 200") != NULL);
    PS_CHECK(strstr(output, "max_y: 3900") != NULL);
    PS_CHECK(ps_cfg_parse(output, output_length, &second, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&second, PS_SET_TOUCH_MIN_X) == 120);
    PS_CHECK(ps_setting_get_int(&second, PS_SET_TOUCH_MAX_X) == 3800);
    PS_CHECK(ps_setting_get_int(&second, PS_SET_TOUCH_MIN_Y) == 200);
    PS_CHECK(ps_setting_get_int(&second, PS_SET_TOUCH_MAX_Y) == 3900);
    ps_settings_defaults(&first);
    PS_CHECK(ps_cfg_write(&first, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "[touch]") != NULL);
    PS_CHECK(strstr(output, "min_x: 0") != NULL);
    PS_CHECK(strstr(output, "max_x: 0") != NULL);
    PS_CHECK(strstr(output, "min_y: 0") != NULL);
    PS_CHECK(strstr(output, "max_y: 0") != NULL);
    expect_invalid("[touch]\nmin_x: -1\n", "min_x");
    expect_invalid("[touch]\nmax_x: 1000001\n", "max_x");
    expect_invalid("[touch]\nmin_y: -1\n", "min_y");
    expect_invalid("[touch]\nmax_y: 1000001\n", "max_y");
    file = fopen(PS_FIXTURE_DIR "/../../config/picoscreen.cfg.example", "rb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        example_length = fread(example, 1, sizeof(example) - 1, file);
        example[example_length] = '\0';
        fclose(file);
        PS_CHECK(ps_cfg_parse(example, example_length, &second, &error) == PS_OK);
        PS_CHECK(ps_setting_get_int(&second, PS_SET_TOUCH_MIN_X) == 0);
        PS_CHECK(ps_setting_get_int(&second, PS_SET_TOUCH_MAX_X) == 0);
        PS_CHECK(ps_setting_get_int(&second, PS_SET_TOUCH_MIN_Y) == 0);
        PS_CHECK(ps_setting_get_int(&second, PS_SET_TOUCH_MAX_Y) == 0);
    }
}

static void test_screen_diagonal_setting(void) {
    ps_settings settings;
    ps_settings reparsed;
    ps_cfg_error error;
    char output[8192];
    size_t output_length = 0;
    ps_settings_defaults(&settings);
    PS_CHECK(ps_setting_find("display", "screen_diagonal_in") == PS_SET_SCREEN_DIAGONAL_IN);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_SCREEN_DIAGONAL_IN) == 0);
    PS_CHECK(ps_setting_set_int(&settings, PS_SET_SCREEN_DIAGONAL_IN, 36) == PS_ERR_INVALID);
    PS_CHECK(ps_setting_set_int(&settings, PS_SET_SCREEN_DIAGONAL_IN, 43) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_SCREEN_DIAGONAL_IN) == 43);

    PS_CHECK(ps_cfg_parse("[display]\nscreen_diagonal_in: 4.3\n",
                          strlen("[display]\nscreen_diagonal_in: 4.3\n"), &settings,
                          &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_SCREEN_DIAGONAL_IN) == 43);
    PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "screen_diagonal_in: 4.3\n") != NULL);
    PS_CHECK(ps_cfg_parse(output, output_length, &reparsed, &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&reparsed, PS_SET_SCREEN_DIAGONAL_IN) == 43);

    {
        const char *values[] = {"3.5", "5.0", "7.0"};
        const int32_t tenths[] = {35, 50, 70};
        for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
            char text[64];
            snprintf(text, sizeof(text), "[display]\nscreen_diagonal_in: %s\n", values[i]);
            PS_CHECK(ps_cfg_parse(text, strlen(text), &settings, &error) == PS_OK);
            PS_CHECK(ps_setting_get_int(&settings, PS_SET_SCREEN_DIAGONAL_IN) == tenths[i]);
        }
    }
    PS_CHECK(ps_cfg_parse("[display]\nscreen_diagonal_in: 0\n",
                          strlen("[display]\nscreen_diagonal_in: 0\n"), &settings,
                          &error) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_SCREEN_DIAGONAL_IN) == 0);
    PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
    PS_CHECK(strstr(output, "screen_diagonal_in: 0\n") != NULL);

    {
        const char *bad[] = {"3.6", "4.2", "8.0", "abc", "4.35", "-1"};
        for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
            char text[64];
            snprintf(text, sizeof(text), "[display]\nscreen_diagonal_in: %s\n", bad[i]);
            PS_CHECK(ps_cfg_parse(text, strlen(text), &settings, &error) == PS_ERR_INVALID);
            PS_CHECK(strcmp(error.key, "screen_diagonal_in") == 0);
            PS_CHECK(error.message != NULL && strcmp(error.message, "validation failed") != 0);
        }
    }
}

static void test_printer_caps(void) {
    char directory[] = "/tmp/pscapsXXXXXX";
    char config_path[256];
    char store_path[256];
    FILE *file;
    ps_printer_caps_cache caps;
    ps_printer_caps_cache loaded;
    ps_printer_profile profile;
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(config_path, sizeof(config_path), "%s/picoscreen.cfg", directory);
    snprintf(store_path, sizeof(store_path), "%s/printers.cfg", directory);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1:7125", "Moonraker") == PS_OK);
    PS_CHECK(ps_printers_caps(0, &caps));
    PS_CHECK(strcmp(caps.firmware, "unknown") == 0);
    PS_CHECK(strcmp(caps.kinematics, "unknown") == 0);
    PS_CHECK(!caps.job_queue && !caps.spoolman && !caps.update_manager && !caps.chamber);
    PS_CHECK(!caps.webcam && !caps.extruder_mpc && !caps.bed_mpc);
    memset(&caps, 0, sizeof(caps));
    strcpy(caps.firmware, "kalico");
    strcpy(caps.kinematics, "corexy");
    caps.job_queue = true;
    caps.update_manager = true;
    caps.chamber = true;
    caps.extruder_mpc = true;
    PS_CHECK(ps_printers_set_caps(0, &caps) == PS_OK);
    PS_CHECK(ps_printers_set_caps(3, &caps) == PS_ERR_INVALID);
    loaded = caps;
    loaded.firmware[0] = 'b';
    loaded.firmware[1] = 'a';
    loaded.firmware[2] = '|';
    loaded.firmware[3] = '\0';
    PS_CHECK(ps_printers_set_caps(0, &loaded) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("Workshop", "10.0.0.5", 7126) == PS_OK);
    PS_CHECK(ps_printers_caps(1, &loaded));
    PS_CHECK(strcmp(loaded.firmware, "unknown") == 0 && !loaded.webcam);
    memset(&loaded, 0, sizeof(loaded));
    strcpy(loaded.firmware, "klipper");
    strcpy(loaded.kinematics, "cartesian");
    loaded.webcam = true;
    PS_CHECK(ps_printers_set_caps(1, &loaded) == PS_OK);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1:7125", "Moonraker") == PS_OK);
    PS_CHECK(ps_printers_count() == 2);
    PS_CHECK(ps_printers_caps(0, &loaded) && strcmp(loaded.firmware, "kalico") == 0);
    PS_CHECK(loaded.job_queue && loaded.update_manager && loaded.chamber && loaded.extruder_mpc);
    PS_CHECK(!loaded.webcam && !loaded.spoolman && !loaded.bed_mpc);
    PS_CHECK(ps_printers_caps(1, &loaded) && strcmp(loaded.firmware, "klipper") == 0);
    PS_CHECK(loaded.webcam && strcmp(loaded.kinematics, "cartesian") == 0);
    profile = *ps_printers_at(1);
    PS_CHECK(strcmp(profile.caps.firmware, "klipper") == 0);
    PS_CHECK(ps_printers_update(1, "Workshop Renamed", "10.0.0.5", 7126) == PS_OK);
    PS_CHECK(ps_printers_caps(1, &loaded) && strcmp(loaded.firmware, "klipper") == 0);
    PS_CHECK(loaded.webcam);
    PS_CHECK(ps_printers_update(1, "Workshop Moved", "10.0.0.6", 7126) == PS_OK);
    PS_CHECK(ps_printers_caps(1, &loaded) && strcmp(loaded.firmware, "unknown") == 0);
    PS_CHECK(!loaded.webcam);
    PS_CHECK(!ps_printers_caps(2, &loaded));
    PS_CHECK(!ps_printers_caps(0, NULL));
    PS_CHECK(ps_printers_set_caps(0, NULL) == PS_ERR_INVALID);

    file = fopen(store_path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        (void)fputs("version: 1\nactive: 0\nprinter: Old|127.0.0.9|7125\n", file);
        fclose(file);
    }
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1:7125", "Moonraker") == PS_OK);
    PS_CHECK(ps_printers_count() == 1);
    PS_CHECK(ps_printers_caps(0, &loaded));
    PS_CHECK(strcmp(loaded.firmware, "unknown") == 0);
    PS_CHECK(strcmp(loaded.kinematics, "unknown") == 0);
    PS_CHECK(!loaded.job_queue && !loaded.spoolman && !loaded.update_manager && !loaded.chamber &&
             !loaded.webcam && !loaded.extruder_mpc && !loaded.bed_mpc);
    PS_CHECK(ps_printers_set_caps(0, &loaded) == PS_OK);
    {
        char text[512];
        size_t got;
        file = fopen(store_path, "rb");
        PS_CHECK(file != NULL);
        got = file != NULL ? fread(text, 1, sizeof(text) - 1, file) : 0;
        if (file != NULL) {
            fclose(file);
        }
        text[got] = '\0';
        PS_CHECK(strstr(text, "version: 2") != NULL);
        PS_CHECK(strstr(text, "caps: unknown|unknown|0") != NULL);
    }
    (void)unlink(store_path);
    (void)unlink(config_path);
    (void)rmdir(directory);
}

static void test_printers_store(void) {
    char directory[] = "/tmp/psprintersXXXXXX";
    char config_path[256];
    char store_path[256];
    char temporary[264];
    char url[192];
    const ps_printer_profile *profile;
    FILE *file;
    size_t index;
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(config_path, sizeof(config_path), "%s/picoscreen.cfg", directory);
    snprintf(store_path, sizeof(store_path), "%s/printers.cfg", directory);
    snprintf(temporary, sizeof(temporary), "%s.tmp", store_path);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1:7125", "Moonraker") == PS_OK);
    PS_CHECK(ps_printers_count() == 1);
    PS_CHECK(ps_printers_active() == 0);
    PS_CHECK(ps_printers_at(1) == NULL);
    profile = ps_printers_at(0);
    PS_CHECK(profile != NULL);
    if (profile != NULL) {
        PS_CHECK(strcmp(profile->name, "Moonraker") == 0);
        PS_CHECK(strcmp(profile->host, "127.0.0.1") == 0);
        PS_CHECK(profile->port == 7125);
    }
    PS_CHECK(ps_printers_url(0, url, sizeof(url)));
    PS_CHECK(strcmp(url, "http://127.0.0.1:7125") == 0);
    PS_CHECK(ps_printers_url(1, url, sizeof(url)) == false);
    PS_CHECK(access(temporary, F_OK) != 0);
    PS_CHECK(access(store_path, F_OK) == 0);
    PS_CHECK(ps_printers_add("Workshop", "10.0.0.5", 7126) == PS_OK);
    PS_CHECK(ps_printers_count() == 2);
    PS_CHECK(ps_printers_add("Duplicate", "10.0.0.5", 7126) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("Bad port", "10.0.0.5", 0) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("Bad host", "10.0.0.5/evil", 7126) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_update(1, "Workshop 2", "127.0.0.2", 80) == PS_OK);
    profile = ps_printers_at(1);
    PS_CHECK(profile != NULL);
    if (profile != NULL) {
        PS_CHECK(strcmp(profile->name, "Workshop 2") == 0);
        PS_CHECK(strcmp(profile->host, "127.0.0.2") == 0);
        PS_CHECK(profile->port == 80);
    }
    PS_CHECK(ps_printers_update(2, "Missing", "127.0.0.3", 80) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_update(0, "", "127.0.0.3", 80) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.9:9999", "Other") == PS_OK);
    PS_CHECK(ps_printers_count() == 2);
    PS_CHECK(ps_printers_active() == 0);
    profile = ps_printers_at(0);
    PS_CHECK(profile != NULL && strcmp(profile->name, "Moonraker") == 0);
    profile = ps_printers_at(1);
    PS_CHECK(profile != NULL && strcmp(profile->name, "Workshop 2") == 0);
    PS_CHECK(ps_printers_url(1, url, sizeof(url)));
    PS_CHECK(strcmp(url, "http://127.0.0.2:80") == 0);
    PS_CHECK(ps_printers_activate(1, url, sizeof(url)) == PS_OK);
    PS_CHECK(strcmp(url, "http://127.0.0.2:80") == 0);
    PS_CHECK(ps_printers_active() == 1);
    PS_CHECK(ps_printers_activate(2, url, sizeof(url)) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_activate(0, url, 4) == PS_ERR_TOO_LARGE);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.9:9999", "Other") == PS_OK);
    PS_CHECK(ps_printers_count() == 2);
    PS_CHECK(ps_printers_active() == 1);
    PS_CHECK(ps_printers_remove(1) == PS_OK);
    PS_CHECK(ps_printers_count() == 1);
    PS_CHECK(ps_printers_active() == 0);
    PS_CHECK(ps_printers_at(0) != NULL && strcmp(ps_printers_at(0)->name, "Moonraker") == 0);
    PS_CHECK(ps_printers_remove(0) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_count() == 1);
    for (index = 1; index < PS_PRINTERS_MAX; index++) {
        char name[32];
        char host[32];
        snprintf(name, sizeof(name), "Profile %u", (unsigned)index);
        snprintf(host, sizeof(host), "10.0.0.%u", (unsigned)(index + 10));
        PS_CHECK(ps_printers_add(name, host, (int32_t)(7100 + index)) == PS_OK);
    }
    PS_CHECK(ps_printers_count() == PS_PRINTERS_MAX);
    PS_CHECK(ps_printers_add("Overflow", "10.0.0.99", 7200) == PS_ERR_TOO_LARGE);
    file = fopen(store_path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        (void)fputs("version: 1\nactive: 9\n", file);
        fclose(file);
    }
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.3", "Seed") == PS_OK);
    PS_CHECK(ps_printers_count() == 1);
    PS_CHECK(ps_printers_active() == 0);
    profile = ps_printers_at(0);
    PS_CHECK(profile != NULL);
    if (profile != NULL) {
        PS_CHECK(strcmp(profile->name, "Seed") == 0);
        PS_CHECK(strcmp(profile->host, "127.0.0.3") == 0);
        PS_CHECK(profile->port == 80);
    }
    PS_CHECK(ps_printers_init(NULL, "http://127.0.0.1:7125", "Moonraker") == PS_ERR_INVALID);
    PS_CHECK(ps_printers_count() == 0);
    (void)unlink(temporary);
    (void)unlink(store_path);
    (void)unlink(config_path);
    (void)rmdir(directory);
}

int main(void) {
    test_registry();
    test_defaults();
    test_parse_aliases_and_modules();
    test_job_queue_alias_and_roundtrip();
    test_roundtrip();
    test_invalid_reason();
    test_save();
    test_invalid();
    test_new_settings_defaults();
    test_new_setting_aliases();
    test_text_value_mapping();
    test_maintenance_roundtrip();
    test_first_run_complete();
    test_dev_mode();
    test_touch_calibration_roundtrip();
    test_screen_diagonal_setting();
    test_printer_caps();
    test_printers_store();
    return ps_test_report("cfg");
}
