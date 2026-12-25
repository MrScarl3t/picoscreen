#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config/ps_cfg.h"
#include "config/ps_printers.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"
#include "test_cfg_internal.h"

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
    PS_CHECK(settings.command_usage.count == 0);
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
    PS_CHECK(ps_setting_set_int(&first, PS_SET_UPDATE_CHANNEL, 2) == PS_OK);
    PS_CHECK(ps_setting_set_string(&first, PS_SET_UPDATE_MANIFEST_URL,
                                   "https://example.invalid/nightly.json") == PS_OK);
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
    PS_CHECK(ps_command_usage_record(&settings.command_usage, "m105"));
    PS_CHECK(ps_command_usage_record(&settings.command_usage, "m105"));
    PS_CHECK(ps_command_usage_record(&settings.command_usage, "status"));
    PS_CHECK(ps_cfg_save(path, &settings) == PS_OK);
    struct stat info;
    PS_CHECK(stat(path, &info) == 0 && (info.st_mode & 0777) == 0644);
    PS_CHECK(chmod(path, 0600) == 0);
    PS_CHECK(ps_cfg_save(path, &settings) == PS_OK);
    PS_CHECK(stat(path, &info) == 0 && (info.st_mode & 0777) == 0600);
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
        PS_CHECK(loaded.command_usage.count == 2);
        PS_CHECK(strcmp(loaded.command_usage.entries[0].name, "M105") == 0);
        PS_CHECK(loaded.command_usage.entries[0].count == 2);
        PS_CHECK(strcmp(loaded.command_usage.entries[1].name, "STATUS") == 0);
        PS_CHECK(loaded.command_usage.entries[1].count == 1);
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

static void test_invalid(void) {
    expect_invalid("[macros]\nuse_m105: 4294967296\n", "use_m105");
    expect_invalid("[macros]\nuse_m105: 1\nuse_M105: 2\n", "use_m105");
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

static void test_save_moonraker_config(void) {
    char directory[] = "/tmp/pscfg-link-XXXXXX";
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    char alias[128], root[128], target[160];
    snprintf(alias, sizeof(alias), "%s/picoscreen.cfg", directory);
    snprintf(root, sizeof(root), "%s/config", directory);
    snprintf(target, sizeof(target), "%s/picoscreen.cfg", root);
    PS_CHECK(mkdir(root, 0700) == 0);
    PS_CHECK(symlink(target, alias) == 0);

    ps_settings settings;
    ps_settings_defaults(&settings);
    PS_CHECK(ps_cfg_save(alias, &settings) == PS_ERR_IO);
    PS_CHECK(ps_cfg_save(target, &settings) == PS_OK);
    PS_CHECK(chmod(target, 0600) == 0);
    if (geteuid() == 0)
        PS_CHECK(chown(target, 65534, 65534) == 0);
    struct stat original = {0}, current = {0};
    PS_CHECK(stat(target, &original) == 0);
    PS_CHECK(ps_setting_set_int(&settings, PS_SET_BACKLIGHT, 42) == PS_OK);
    PS_CHECK(ps_cfg_save(alias, &settings) == PS_OK);
    PS_CHECK(lstat(alias, &current) == 0 && S_ISLNK(current.st_mode));
    PS_CHECK(stat(target, &current) == 0 && S_ISREG(current.st_mode) &&
             (current.st_mode & 0777) == 0600 && current.st_uid == original.st_uid &&
             current.st_gid == original.st_gid);
    FILE *file = fopen(target, "rb");
    PS_CHECK(file != NULL);
    if (file) {
        char text[8192];
        size_t length = fread(text, 1, sizeof(text), file);
        fclose(file);
        ps_settings loaded;
        PS_CHECK(ps_cfg_parse(text, length, &loaded, NULL) == PS_OK);
        PS_CHECK(ps_setting_get_int(&loaded, PS_SET_BACKLIGHT) == 42);
    }
    PS_CHECK(unlink(alias) == 0);
    PS_CHECK(unlink(target) == 0);
    PS_CHECK(rmdir(root) == 0);
    PS_CHECK(rmdir(directory) == 0);
}

int main(void) {
    test_registry();
    test_defaults();
    test_parse_aliases_and_modules();
    test_job_queue_alias_and_roundtrip();
    test_roundtrip();
    test_invalid_reason();
    test_save();
    test_save_moonraker_config();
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
    test_setting_registry_classification();
    return ps_test_report("cfg");
}
