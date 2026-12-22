#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config/ps_cfg.h"
#include "config/ps_printers.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"
#include "test_cfg_internal.h"

void test_touch_calibration_roundtrip(void) {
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

void test_screen_diagonal_setting(void) {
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

    const int32_t sleep_seconds[] = {0, 60, 180, 300, 600, 900, 1800};
    for (size_t i = 0; i < sizeof(sleep_seconds) / sizeof(sleep_seconds[0]); i++) {
        PS_CHECK(ps_setting_set_int(&settings, PS_SET_AUTO_SLEEP, sleep_seconds[i]) == PS_OK);
        PS_CHECK(ps_cfg_write(&settings, output, sizeof(output), &output_length) == PS_OK);
        PS_CHECK(ps_cfg_parse(output, output_length, &reparsed, &error) == PS_OK);
        PS_CHECK(ps_setting_get_int(&reparsed, PS_SET_AUTO_SLEEP) == sleep_seconds[i]);
    }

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
