/*
 * Purpose: Applies profile, media, graph, developer display and calibration preferences.
 * Ownership: Mutates only caller-owned app state and models.
 * Threading: Single runtime poll-loop and UI owner.
 * Lifetime: App owns the state and callbacks do not retain borrowed pointers.
 * Related: app/ps_app.c, app/ps_app_runtime_internal.h.
 */
#include "app/ps_app_runtime_internal.h"

#include "config/ps_policy.h"

static bool preset_bool(ps_settings *settings, ps_setting_id id, bool value) {
    return ps_policy_setting_key_allowed(ps_setting_meta_at(id)->key) &&
           ps_setting_set_bool(settings, id, value) == PS_OK;
}

static bool preset_int(ps_settings *settings, ps_setting_id id, int32_t value) {
    return ps_policy_setting_key_allowed(ps_setting_meta_at(id)->key) &&
           ps_setting_set_int(settings, id, value) == PS_OK;
}

static void update_sheet_offset(ps_app *app, ps_setting_id id, uint8_t index, int32_t value) {
    int32_t offset = ps_app_clamp_i32(value, -5000, 5000);
    if (ps_setting_set_int(&app->options.settings, id, offset) != PS_OK) {
        return;
    }
    app->model.sheet_offsets_milli[index] = offset;
    ps_app_mark_config_dirty(app);
    app->ui_refresh_pending = true;
}

bool ps_app_settings_profile(ps_app *app, ps_ui_setting_kind kind, int32_t value) {
    switch (kind) {
    case PS_UI_SETTING_PROFILE: {
        int32_t profile = ps_app_clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_PROFILE, profile) != PS_OK) {
            return true;
        }
        app->model.profile = profile;
        if (profile < 3) {
            bool eco = profile == 0;
            bool full = profile == 2;
            bool show_graph = !eco;
            bool animations = !eco;
            bool thumbnails = !eco;
            int32_t graph_pts = full ? 120 : 30;
            int32_t poll_hz = full ? 2 : 1;
            bool bed_mesh = full;
            bool shaper = !eco;
            bool low_power = eco;
            bool camera = !eco;
            ps_settings *settings = &app->options.settings;
            if (preset_bool(settings, PS_SET_SHOW_GRAPH, show_graph))
                app->model.show_graph = show_graph;
            if (preset_bool(settings, PS_SET_ANIMATIONS, animations))
                app->model.animations = animations;
            if (preset_bool(settings, PS_SET_THUMBNAILS, thumbnails))
                app->model.thumbnails = thumbnails;
            if (preset_int(settings, PS_SET_GRAPH_HISTORY_PTS, graph_pts))
                app->model.graph_history_pts = graph_pts;
            if (preset_int(settings, PS_SET_POLL_RATE_HZ, poll_hz))
                app->model.poll_rate_hz = poll_hz;
            (void)preset_bool(settings, PS_SET_BED_MESH_3D, bed_mesh);
            (void)preset_bool(settings, PS_SET_SHAPER_GRAPH, shaper);
            (void)preset_bool(settings, PS_SET_LOW_POWER_POLL, low_power);
            if (ps_policy_setting_key_allowed("features.camera"))
                (void)ps_module_set(settings, PS_MODULE_CAMERA, camera);
            app->model.modules = settings->modules | PS_MODULE_CONFIGURED;
        }
        ps_app_mark_config_dirty(app);
        if (lv_is_initialized())
            ps_ui_set_model(&app->model);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_SHOW_GRAPH: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_SHOW_GRAPH, enabled) != PS_OK) {
            return true;
        }
        app->model.show_graph = enabled;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_OVERVIEW_MODE: {
        int32_t mode = ps_app_clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_OVERVIEW_MODE, mode) != PS_OK) {
            return true;
        }
        app->model.overview_mode = mode;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_GRAPH_HISTORY_PTS: {
        int32_t points = ps_app_clamp_i32(value, 10, 600);
        if (ps_setting_set_int(&app->options.settings, PS_SET_GRAPH_HISTORY_PTS, points) != PS_OK) {
            return true;
        }
        app->model.graph_history_pts = points;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_THUMBNAILS: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_THUMBNAILS, enabled) != PS_OK) {
            return true;
        }
        app->model.thumbnails = enabled;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_FILE_LAYOUT: {
        int32_t layout = ps_app_clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_FILE_LAYOUT, layout) != PS_OK) {
            return true;
        }
        app->model.file_layout = (uint8_t)layout;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_CONSOLE_DIRECTION: {
        int32_t direction =
            ps_app_clamp_i32(value, PS_CONSOLE_TOP_TO_BOTTOM, PS_CONSOLE_BOTTOM_TO_TOP);
        if (ps_setting_set_int(&app->options.settings, PS_SET_CONSOLE_DIRECTION, direction) !=
            PS_OK)
            return true;
        app->model.console_direction = (ps_console_direction)direction;
        ps_app_mark_config_dirty(app);
        return true;
    }
    case PS_UI_SETTING_ANIMATIONS: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_ANIMATIONS, enabled) != PS_OK) {
            return true;
        }
        app->model.animations = enabled;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_POLL_RATE_HZ: {
        int32_t rate = ps_app_clamp_i32(value, 1, 30);
        if (ps_setting_set_int(&app->options.settings, PS_SET_POLL_RATE_HZ, rate) != PS_OK) {
            return true;
        }
        app->model.poll_rate_hz = rate;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_CHANGED_ONLY: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_CHANGED_ONLY, enabled) != PS_OK) {
            return true;
        }
        app->model.changed_only = enabled;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_CONSOLE_LIMIT: {
        int32_t limit = ps_app_clamp_i32(value, 0, 1000);
        if (ps_setting_set_int(&app->options.settings, PS_SET_CONSOLE_LIMIT, limit) != PS_OK) {
            return true;
        }
        app->model.console_limit = limit;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_DEBUG_OVERLAY: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_DEBUG_OVERLAY, enabled) != PS_OK) {
            return true;
        }
        app->model.debug_overlay = enabled;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_TOUCH_TARGETS: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_TOUCH_TARGETS, enabled) != PS_OK) {
            return true;
        }
        app->model.touch_targets = enabled;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_ACTIVE_SHEET: {
        int32_t sheet = ps_app_clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_ACTIVE_SHEET, sheet) != PS_OK) {
            return true;
        }
        app->model.active_sheet = sheet;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_SHEET_OFFSET_0:
        update_sheet_offset(app, PS_SET_SHEET_OFFSET_0, 0, value);
        return true;
    case PS_UI_SETTING_SHEET_OFFSET_1:
        update_sheet_offset(app, PS_SET_SHEET_OFFSET_1, 1, value);
        return true;
    case PS_UI_SETTING_SHEET_OFFSET_2:
        update_sheet_offset(app, PS_SET_SHEET_OFFSET_2, 2, value);
        return true;
    case PS_UI_SETTING_SHEET_OFFSET_3:
        update_sheet_offset(app, PS_SET_SHEET_OFFSET_3, 3, value);
        return true;
    case PS_UI_SETTING_MPC_FAN_BREAKPOINTS: {
        int32_t points = ps_app_clamp_i32(value, 0, 7);
        if (ps_setting_set_int(&app->options.settings, PS_SET_MPC_FAN_BREAKPOINTS, points) !=
            PS_OK) {
            return true;
        }
        app->model.mpc_fan_breakpoints = points;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    case PS_UI_SETTING_MPC_AMBIENT_SENSOR: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_MPC_AMBIENT_SENSOR, enabled) !=
            PS_OK) {
            return true;
        }
        app->model.mpc_ambient_sensor = enabled;
        ps_app_mark_config_dirty(app);
        app->ui_refresh_pending = true;
        return true;
    }
    default:
        return false;
    }
}
