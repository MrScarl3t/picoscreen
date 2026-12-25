/*
 * Purpose: Shares app lifecycle, UI callbacks and configuration helper contracts.
 * Ownership: All operations use caller-owned app state and settings.
 * Threading: Single poll-loop and LVGL owner; no concurrent model mutation.
 * Lifetime: No retained model pointers; callbacks use the app as user context.
 * Related: app/ps_app.c, app/ps_app_model.c, app/ps_app_config.c.
 */
#ifndef PS_APP_RUNTIME_INTERNAL_H
#define PS_APP_RUNTIME_INTERNAL_H

#include "app/ps_app_internal.h"
#include "ui/ps_ui.h"

const char *ps_app_language_code(int32_t index);
void ps_app_mark_config_dirty(ps_app *app);
bool ps_app_save_config_now(ps_app *app);
void ps_app_model_apply_settings(ps_app *app);
void ps_app_model_apply_identity(ps_app *app);
void ps_app_model_defaults(ps_app *app);
void ps_app_apply_settings_effects(ps_app *app);
void ps_app_theme_changed(ps_ui_m3_mode_t mode, uint32_t seed, void *user);
size_t ps_app_cfg_preview_cb(char *out, size_t cap, void *user);
bool ps_app_cfg_get_cb(const char *key, char *out, size_t cap, void *user);
bool ps_app_cfg_set_cb(const char *key, const char *value, void *user);
bool ps_app_cfg_reset_cb(const char *key, void *user);
bool ps_app_config_export(ps_app *app);
bool ps_app_config_import(ps_app *app);
bool ps_app_config_reset(ps_app *app);
void ps_app_setting_changed(ps_ui_setting_kind kind, int32_t value, void *user);
bool ps_app_action_requested(ps_ui_action action, int32_t arg, void *user);
void ps_app_reset_runtime(ps_app *app);
ps_err_t ps_app_session_switch(ps_app *app, const char *url);
bool ps_app_settings_display(ps_app *app, ps_ui_setting_kind kind, int32_t value);
bool ps_app_settings_profile(ps_app *app, ps_ui_setting_kind kind, int32_t value);

static inline int32_t ps_app_clamp_i32(int32_t value, int32_t low, int32_t high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

#endif /* PS_APP_RUNTIME_INTERNAL_H */
