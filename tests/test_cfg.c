#include <stdio.h>
#include <string.h>

#include "config/ps_cfg.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"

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
}

static void test_defaults(void) {
    ps_settings settings;
    char why[96];
    ps_settings_defaults(&settings);
    PS_CHECK(ps_settings_validate(&settings, why, sizeof(why)) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_THEME_MODE) == 0);
    PS_CHECK(ps_setting_get_color(&settings, PS_SET_SEED_COLOR) == 0x6750A4u);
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
    PS_CHECK(ps_module_set(&first, PS_MODULE_CAMERA, true) == PS_OK);
    PS_CHECK(ps_cfg_write(&first, output, sizeof(output), &first_length) == PS_OK);
    PS_CHECK(ps_cfg_parse(output, first_length, &second, &error) == PS_OK);
    PS_CHECK(ps_cfg_write(&second, again, sizeof(again), &second_length) == PS_OK);
    PS_CHECK(first_length == second_length);
    PS_CHECK(strcmp(output, again) == 0);
    PS_CHECK(memcmp(first.values, second.values, sizeof(first.values)) == 0);
    PS_CHECK(first.modules == second.modules);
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

int main(void) {
    test_registry();
    test_defaults();
    test_parse_aliases_and_modules();
    test_roundtrip();
    test_invalid();
    return ps_test_report("cfg");
}
