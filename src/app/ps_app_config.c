/*
 * Purpose: Handles configuration editors, persistence and deferred UI refresh.
 * Ownership: Mutates only caller-owned app state and models.
 * Threading: Single runtime poll-loop and UI owner.
 * Lifetime: App owns the state and callbacks do not retain borrowed pointers.
 * Related: app/ps_app.c, app/ps_app_runtime_internal.h.
 */
#include "app/ps_app_runtime_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/ps_cfg.h"
#include "config/ps_policy.h"
#include "core/ps_time.h"
void ps_app_mark_config_dirty(ps_app *app) {
    if (app == NULL || app->bench || app->options.config_path[0] == '\0') {
        return;
    }
    app->config_dirty = true;
    app->config_save_due_ms = ps_now_ms() + PS_APP_CONFIG_SAVE_DEBOUNCE_MS;
}

bool ps_app_save_config_now(ps_app *app) {
    if (app == NULL || app->bench || app->options.config_path[0] == '\0') {
        return false;
    }
    if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
        app->config_dirty = false;
        app->config_save_due_ms = 0;
        return true;
    }
    ps_app_mark_config_dirty(app);
    return false;
}

void ps_app_theme_changed(ps_ui_m3_mode_t mode, uint32_t seed, void *user) {
    ps_app *app = (ps_app *)user;
    if (app == NULL || !ps_policy_allow_theme_edit()) {
        return;
    }
    /* Keep the authoritative app model and settings in sync with a live UI
     * toggle; otherwise the next status update would revert the palette. */
    app->model.theme = mode;
    app->model.seed = seed ? seed : 0x3B82F6u;
    (void)ps_setting_set_int(&app->options.settings, PS_SET_THEME_MODE,
                             mode == PS_UI_M3_MODE_LIGHT ? 1 : 0);
    (void)ps_setting_set_color(&app->options.settings, PS_SET_SEED_COLOR, app->model.seed);
    (void)ps_app_save_config_now(app);
}

size_t ps_app_cfg_preview_cb(char *out, size_t cap, void *user) {
    ps_app *app = (ps_app *)user;
    size_t length = 0;
    if (app == NULL || out == NULL || cap == 0) {
        return 0;
    }
    if (ps_cfg_write(&app->options.settings, out, cap, &length) != PS_OK || length >= cap) {
        return 0;
    }
    return length;
}

static bool cfg_split_key(const char *key, char *section, size_t section_cap, char *name,
                          size_t name_cap) {
    const char *dot = key != NULL ? strchr(key, '.') : NULL;
    size_t section_length;
    size_t name_length;
    if (dot == NULL || dot == key || dot[1] == '\0') {
        return false;
    }
    section_length = (size_t)(dot - key);
    name_length = strlen(dot + 1);
    if (section_length >= section_cap || name_length >= name_cap) {
        return false;
    }
    memcpy(section, key, section_length);
    section[section_length] = '\0';
    memcpy(name, dot + 1, name_length + 1);
    return true;
}

bool ps_app_cfg_get_cb(const char *key, char *out, size_t cap, void *user) {
    ps_app *app = (ps_app *)user;
    char section[24];
    char name[PS_SETTING_KEY_MAX];
    ps_setting_id id;
    const ps_setting_meta *meta;
    int written;
    if (app == NULL || out == NULL || cap == 0 ||
        !cfg_split_key(key, section, sizeof(section), name, sizeof(name))) {
        return false;
    }
    id = ps_setting_find(section, name);
    if (id >= PS_SET_COUNT) {
        ps_module_id module = ps_module_find(section, name);
        if (module >= PS_MODULE_COUNT)
            return false;
        written = snprintf(out, cap, "%s",
                           ps_module_enabled(&app->options.settings, module) ? "true" : "false");
        return written >= 0 && (size_t)written < cap;
    }
    meta = ps_setting_meta_at(id);
    if (meta == NULL) {
        return false;
    }
    switch (meta->type) {
    case PS_SETTING_BOOL:
        written = snprintf(out, cap, "%s",
                           ps_setting_get_bool(&app->options.settings, id) ? "true" : "false");
        break;
    case PS_SETTING_INT:
        written = snprintf(out, cap, "%ld", (long)ps_setting_get_int(&app->options.settings, id));
        break;
    case PS_SETTING_DECIMAL: {
        int32_t tenths = ps_setting_get_int(&app->options.settings, id);
        if (tenths == 0) {
            written = snprintf(out, cap, "0");
        } else {
            written = snprintf(out, cap, "%s%ld.%ld", tenths < 0 ? "-" : "",
                               labs((long)(tenths / 10)), labs((long)(tenths % 10)));
        }
        break;
    }
    case PS_SETTING_COLOR:
        written = snprintf(out, cap, "#%06lX",
                           (unsigned long)ps_setting_get_color(&app->options.settings, id));
        break;
    case PS_SETTING_STRING:
        written = snprintf(out, cap, "%s", ps_setting_get_string(&app->options.settings, id));
        break;
    default:
        return false;
    }
    return written >= 0 && (size_t)written < cap;
}

bool ps_app_cfg_set(ps_app *app, const char *key, const char *value) {
    char section[24];
    char name[PS_SETTING_KEY_MAX];
    char why[96];
    ps_setting_id id;
    if (app == NULL || value == NULL ||
        !cfg_split_key(key, section, sizeof(section), name, sizeof(name))) {
        return false;
    }
    id = ps_setting_find(section, name);
    if (!ps_policy_setting_key_allowed(key))
        return false;
    if (id >= PS_SET_COUNT) {
        ps_module_id module = ps_module_find(section, name);
        if (module >= PS_MODULE_COUNT ||
            (strcmp(value, "true") != 0 && strcmp(value, "false") != 0) ||
            ps_module_set(&app->options.settings, module, strcmp(value, "true") == 0) != PS_OK)
            return false;
        ps_app_mark_config_dirty(app);
        ps_app_model_apply_settings(app);
        app->ui_refresh_pending = true;
        return true;
    }
    if (((id == PS_SET_UPDATE_CHANNEL || id == PS_SET_UPDATE_MANIFEST_URL) &&
         !ps_policy_allow_updates_ui())) {
        return false;
    }
    why[0] = '\0';
    if (ps_setting_parse_text(&app->options.settings, id, value, why, sizeof(why)) != PS_OK) {
        return false;
    }
    ps_app_mark_config_dirty(app);
    if (id == PS_SET_BACKLIGHT || id == PS_SET_AUTO_SLEEP || id == PS_SET_DISPLAY_ROTATE ||
        id == PS_SET_DIM_LEVEL || id == PS_SET_AUTO_RECONNECT || id == PS_SET_NETWORK_TIMEOUT) {
        ps_app_apply_settings_effects(app);
    } else {
        ps_app_model_apply_settings(app);
        app->ui_refresh_pending = true;
    }
    if (id == PS_SET_SCREEN_DIAGONAL_IN) {
        ps_app_model_apply_settings(app);
        ps_app_device_set_diagonal(
            app, ps_setting_get_int(&app->options.settings, PS_SET_SCREEN_DIAGONAL_IN));
        app->ui_refresh_pending = true;
    }
    if (id == PS_SET_TOUCH_MIN_X || id == PS_SET_TOUCH_MAX_X || id == PS_SET_TOUCH_MIN_Y ||
        id == PS_SET_TOUCH_MAX_Y) {
        ps_app_touch_apply_calibration(app, true);
    }
    return true;
}

bool ps_app_cfg_set_cb(const char *key, const char *value, void *user) {
    return ps_app_cfg_set((ps_app *)user, key, value);
}

bool ps_app_cfg_reset_cb(const char *key, void *user) {
    ps_app *app = (ps_app *)user;
    char section[24];
    char name[PS_SETTING_KEY_MAX];
    char why[96];
    ps_setting_id id;
    const ps_setting_meta *meta;
    if (app == NULL || !cfg_split_key(key, section, sizeof(section), name, sizeof(name))) {
        return false;
    }
    id = ps_setting_find(section, name);
    if (id >= PS_SET_COUNT || !ps_policy_setting_key_allowed(key) ||
        ((id == PS_SET_UPDATE_CHANNEL || id == PS_SET_UPDATE_MANIFEST_URL) &&
         !ps_policy_allow_updates_ui())) {
        return false;
    }
    meta = ps_setting_meta_at(id);
    if (meta == NULL || meta->default_text == NULL) {
        return false;
    }
    why[0] = '\0';
    if (ps_setting_parse_text(&app->options.settings, id, meta->default_text, why, sizeof(why)) !=
        PS_OK) {
        return false;
    }
    ps_app_mark_config_dirty(app);
    if (id == PS_SET_BACKLIGHT || id == PS_SET_AUTO_SLEEP || id == PS_SET_DISPLAY_ROTATE ||
        id == PS_SET_DIM_LEVEL || id == PS_SET_AUTO_RECONNECT || id == PS_SET_NETWORK_TIMEOUT) {
        ps_app_apply_settings_effects(app);
    } else {
        ps_app_model_apply_settings(app);
        app->ui_refresh_pending = true;
    }
    if (id == PS_SET_SCREEN_DIAGONAL_IN) {
        ps_app_device_set_diagonal(app, ps_setting_get_int(&app->options.settings, id));
    }
    if (id == PS_SET_TOUCH_MIN_X || id == PS_SET_TOUCH_MAX_X || id == PS_SET_TOUCH_MIN_Y ||
        id == PS_SET_TOUCH_MAX_Y) {
        ps_app_touch_apply_calibration(app, true);
    }
    app->ui_refresh_pending = true;
    return true;
}

void ps_app_config_tick(ps_app *app, int64_t now) {
    if (app == NULL) {
        return;
    }
    if (app->ui_refresh_pending) {
        app->ui_refresh_pending = false;
        ps_ui_set_model(&app->model);
        ps_ui_refresh_screen();
    }
    if (!app->config_dirty || app->bench || app->options.config_path[0] == '\0') {
        return;
    }
    if (now < app->config_save_due_ms) {
        return;
    }
    if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
        app->config_dirty = false;
    } else {
        app->config_save_due_ms = now + 2000;
    }
}
