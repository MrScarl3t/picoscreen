/*
 * Purpose: Applies display, interaction, connection and first-run preferences.
 * Ownership: Mutates only caller-owned app state and models.
 * Threading: Single runtime poll-loop and UI owner.
 * Lifetime: App owns the state and callbacks do not retain borrowed pointers.
 * Related: app/ps_app.c, app/ps_app_runtime_internal.h.
 */
#include "app/ps_app_runtime_internal.h"

#include "config/ps_policy.h"
bool ps_app_settings_display(ps_app *app, ps_ui_setting_kind kind, int32_t value) {
    switch (kind) {
    case PS_UI_SETTING_BACKLIGHT: {
        int32_t level = ps_app_clamp_i32(value, 0, 100);
        if (ps_setting_set_int(&app->options.settings, PS_SET_BACKLIGHT, level) != PS_OK) {
            return true;
        }
        app->model.backlight = level;
        (void)ps_backlight_set(&app->backlight, level);
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_ROTATION: {
        int32_t rotation = value;
        if (rotation != 0 && rotation != 90 && rotation != 180 && rotation != 270) {
            return true;
        }
        if (ps_setting_set_int(&app->options.settings, PS_SET_DISPLAY_ROTATE, rotation) != PS_OK) {
            return true;
        }
        app->options.rotation = rotation;
        app->model.rotation = rotation;
        if (ps_fbdev_set_rotation(&app->fb, rotation) && app->display != NULL) {
            lv_display_set_resolution(app->display, app->fb.width, app->fb.height);
        }
        if (app->touch_ready) {
            (void)ps_evdev_set_rotation(&app->touch, rotation);
            ps_evdev_set_screen(&app->touch, app->fb.width, app->fb.height);
        }
        ps_app_device_set_rotation(app, rotation);
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_SCREEN_DIAGONAL: {
        int32_t tenths = value;
        if (tenths != 0 && tenths != 35 && tenths != 43 && tenths != 50 && tenths != 70) {
            return true;
        }
        if (ps_setting_set_int(&app->options.settings, PS_SET_SCREEN_DIAGONAL_IN, tenths) !=
            PS_OK) {
            return true;
        }
        app->model.screen_diagonal_tenths = tenths;
        ps_app_device_set_diagonal(app, tenths);
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_AUTO_SLEEP: {
        int32_t seconds = ps_app_clamp_i32(value, 0, 3600);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AUTO_SLEEP, seconds) != PS_OK) {
            return true;
        }
        app->model.auto_sleep = seconds;
        ps_power_set_auto_sleep(&app->power, seconds);
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_MOTION_LEVEL: {
        int32_t level = ps_app_clamp_i32(value, 0, 2);
        if (ps_setting_set_int(&app->options.settings, PS_SET_MOTION_LEVEL, level) != PS_OK) {
            return true;
        }
        app->model.motion_level = level;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_FONT: {
        int32_t font = ps_app_clamp_i32(value, 0, 4);
        if (ps_setting_set_int(&app->options.settings, PS_SET_FONT, font) != PS_OK) {
            return true;
        }
        app->model.font = font;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_MOTION_SPEED: {
        int32_t speed = ps_app_clamp_i32(value, 50, 200);
        if (ps_setting_set_int(&app->options.settings, PS_SET_MOTION_SPEED, speed) != PS_OK) {
            return true;
        }
        app->model.motion_speed = speed;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_SLEEP_DURING_PRINT: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_SLEEP_DURING_PRINT, enabled) !=
            PS_OK) {
            return true;
        }
        app->model.sleep_during_print = enabled;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_AMBIENT_MODE: {
        int32_t mode = ps_app_clamp_i32(value, 0, 2);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AMBIENT_MODE, mode) != PS_OK) {
            return true;
        }
        app->model.ambient_mode = mode;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_AMBIENT_BRIGHTNESS: {
        int32_t brightness = ps_app_clamp_i32(value, 10, 100);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AMBIENT_BRIGHTNESS, brightness) !=
            PS_OK) {
            return true;
        }
        app->model.ambient_brightness = brightness;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_AMBIENT_CONTENT: {
        int32_t content = ps_app_clamp_i32(value, 0, 1);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AMBIENT_CONTENT, content) != PS_OK) {
            return true;
        }
        app->model.ambient_content = content;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_AMBIENT_PIXEL_SHIFT: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_AMBIENT_PIXEL_SHIFT, enabled) !=
            PS_OK) {
            return true;
        }
        app->model.ambient_pixel_shift = enabled;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_ESTOP_MODE: {
        int32_t mode = ps_app_clamp_i32(value, 0, 2);
        if (ps_setting_set_int(&app->options.settings, PS_SET_ESTOP_MODE, mode) != PS_OK) {
            return true;
        }
        app->model.estop_mode = mode;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_TOUCH_LOCK_HOLD: {
        int32_t hold = ps_app_clamp_i32(value, 100, 5000);
        if (ps_setting_set_int(&app->options.settings, PS_SET_TOUCH_LOCK_HOLD_MS, hold) != PS_OK) {
            return true;
        }
        app->model.touch_lock_hold_ms = hold;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_FAULT_ATTENTION: {
        int32_t mode = ps_app_clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_FAULT_ATTENTION, mode) != PS_OK) {
            return true;
        }
        app->model.fault_attention = mode;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_LOG_LEVEL: {
        int32_t level = ps_app_clamp_i32(value, 0, 4);
        if (ps_setting_set_int(&app->options.settings, PS_SET_LOG_LEVEL, level) != PS_OK) {
            return true;
        }
        app->model.log_level = level;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_LANGUAGE: {
        int32_t index = ps_app_clamp_i32(value, 0, 4);
        if (ps_setting_set_string(&app->options.settings, PS_SET_LANGUAGE,
                                  ps_app_language_code(index)) != PS_OK) {
            return true;
        }
        app->model.language = index;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_AUTO_RECONNECT: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_AUTO_RECONNECT, enabled) != PS_OK) {
            return true;
        }
        app->model.auto_reconnect = enabled;
        if (app->session_ready) {
            ps_session_set_auto_reconnect(&app->session, enabled);
        }
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_FIRST_RUN_COMPLETE: {
        bool complete = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_FIRST_RUN_COMPLETE, complete) !=
            PS_OK) {
            return true;
        }
        app->model.first_run_complete = complete;
        (void)ps_app_save_config_now(app);
        return true;
    }
#if !PS_OEM_LOCK_DEV
    case PS_UI_SETTING_DEV_MODE: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_DEV_MODE, enabled) != PS_OK) {
            return true;
        }
        app->model.dev_mode = enabled && ps_policy_allow_dev_mode();
        ps_app_mark_config_dirty(app);
        ps_ui_set_model(&app->model);
        app->ui_refresh_pending = true;
        return true;
    }
#endif
    default:
        return false;
    }
}
