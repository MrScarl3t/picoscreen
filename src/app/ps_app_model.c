/*
 * Purpose: Derives and resets the UI model and applies settings to active devices.
 * Ownership: Mutates only caller-owned app state and models.
 * Threading: Single runtime poll-loop and UI owner.
 * Lifetime: App owns the state and callbacks do not retain borrowed pointers.
 * Related: app/ps_app.c, app/ps_app_runtime_internal.h.
 */
#include "app/ps_app_runtime_internal.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
static const char *const k_language_codes[] = {"en", "nl", "de", "fr", "es"};
static const char *const k_locale_codes[] = {"en_us", "nl_nl", "de_de", "fr_fr", "es_es"};

static int32_t language_index(const char *code) {
    size_t index;
    for (index = 0; index < sizeof(k_language_codes) / sizeof(k_language_codes[0]); index++) {
        if (code != NULL && (strcmp(code, k_language_codes[index]) == 0 ||
                             strcmp(code, k_locale_codes[index]) == 0)) {
            return (int32_t)index;
        }
    }
    return 0;
}

const char *ps_app_language_code(int32_t index) {
    index = ps_app_clamp_i32(index, 0, 4);
    return k_locale_codes[index];
}

void ps_app_model_apply_settings(ps_app *app) {
    const ps_settings *settings = &app->options.settings;
    app->model.modules = settings->modules | PS_MODULE_CONFIGURED;
    int32_t theme = ps_setting_get_int(settings, PS_SET_THEME_MODE);
    app->model.theme = theme == 1 ? PS_UI_M3_MODE_LIGHT : PS_UI_M3_MODE_DARK;
    app->model.seed = ps_setting_get_color(settings, PS_SET_SEED_COLOR);
    app->model.rotation = app->options.rotation;
    app->model.screen_diagonal_tenths = ps_setting_get_int(settings, PS_SET_SCREEN_DIAGONAL_IN);
    app->model.backlight = ps_setting_get_int(settings, PS_SET_BACKLIGHT);
    app->model.auto_sleep = ps_setting_get_int(settings, PS_SET_AUTO_SLEEP);
    app->model.motion_level = ps_setting_get_int(settings, PS_SET_MOTION_LEVEL);
    app->model.font = ps_setting_get_int(settings, PS_SET_FONT);
    app->model.motion_speed = ps_setting_get_int(settings, PS_SET_MOTION_SPEED);
    app->model.sleep_during_print = ps_setting_get_bool(settings, PS_SET_SLEEP_DURING_PRINT);
    app->model.ambient_mode = ps_setting_get_int(settings, PS_SET_AMBIENT_MODE);
    app->model.ambient_brightness = ps_setting_get_int(settings, PS_SET_AMBIENT_BRIGHTNESS);
    app->model.ambient_content = ps_setting_get_int(settings, PS_SET_AMBIENT_CONTENT);
    app->model.ambient_pixel_shift = ps_setting_get_bool(settings, PS_SET_AMBIENT_PIXEL_SHIFT);
    app->model.estop_mode = ps_setting_get_int(settings, PS_SET_ESTOP_MODE);
    app->model.touch_lock_hold_ms = ps_setting_get_int(settings, PS_SET_TOUCH_LOCK_HOLD_MS);
    app->model.fault_attention = ps_setting_get_int(settings, PS_SET_FAULT_ATTENTION);
    app->model.log_level = ps_setting_get_int(settings, PS_SET_LOG_LEVEL);
    app->model.language = language_index(ps_setting_get_string(settings, PS_SET_LANGUAGE));
    app->model.auto_reconnect = ps_setting_get_bool(settings, PS_SET_AUTO_RECONNECT);
    app->model.first_run_complete = ps_setting_get_bool(settings, PS_SET_FIRST_RUN_COMPLETE);
    app->model.dev_mode =
        ps_policy_allow_dev_mode() && ps_setting_get_bool(settings, PS_SET_DEV_MODE);
    app->model.profile = ps_setting_get_int(settings, PS_SET_PROFILE);
    app->model.show_graph = ps_setting_get_bool(settings, PS_SET_SHOW_GRAPH);
    app->model.overview_mode = ps_setting_get_int(settings, PS_SET_OVERVIEW_MODE);
    app->model.graph_history_pts = ps_setting_get_int(settings, PS_SET_GRAPH_HISTORY_PTS);
    app->model.thumbnails = ps_setting_get_bool(settings, PS_SET_THUMBNAILS);
    app->model.file_layout =
        (uint8_t)ps_app_clamp_i32(ps_setting_get_int(settings, PS_SET_FILE_LAYOUT), 0, 3);
    app->model.console_direction =
        (ps_console_direction)ps_setting_get_int(settings, PS_SET_CONSOLE_DIRECTION);
    app->model.animations = ps_setting_get_bool(settings, PS_SET_ANIMATIONS);
    app->model.poll_rate_hz = ps_setting_get_int(settings, PS_SET_POLL_RATE_HZ);
    app->model.changed_only = ps_setting_get_bool(settings, PS_SET_CHANGED_ONLY);
    app->model.console_limit = ps_setting_get_int(settings, PS_SET_CONSOLE_LIMIT);
    app->model.debug_overlay = ps_setting_get_bool(settings, PS_SET_DEBUG_OVERLAY);
    app->model.touch_targets = ps_setting_get_bool(settings, PS_SET_TOUCH_TARGETS);
    app->model.network_timeout = ps_setting_get_int(settings, PS_SET_NETWORK_TIMEOUT);
    app->model.maint_carbon_h = ps_setting_get_int(settings, PS_SET_MAINT_CARBON_H);
    app->model.maint_nozzle_h = ps_setting_get_int(settings, PS_SET_MAINT_NOZZLE_H);
    app->model.maint_lube_h = ps_setting_get_int(settings, PS_SET_MAINT_LUBE_H);
    app->model.active_sheet = ps_setting_get_int(settings, PS_SET_ACTIVE_SHEET);
    app->model.sheet_offsets_milli[0] = ps_setting_get_int(settings, PS_SET_SHEET_OFFSET_0);
    app->model.sheet_offsets_milli[1] = ps_setting_get_int(settings, PS_SET_SHEET_OFFSET_1);
    app->model.sheet_offsets_milli[2] = ps_setting_get_int(settings, PS_SET_SHEET_OFFSET_2);
    app->model.sheet_offsets_milli[3] = ps_setting_get_int(settings, PS_SET_SHEET_OFFSET_3);
    app->model.mpc_fan_breakpoints = ps_setting_get_int(settings, PS_SET_MPC_FAN_BREAKPOINTS);
    app->model.mpc_ambient_sensor = ps_setting_get_bool(settings, PS_SET_MPC_AMBIENT_SENSOR);
}

void ps_app_model_apply_identity(ps_app *app) {
    ps_app_model_apply_settings(app);
    app->model.link_state = PS_LINK_DISCONNECTED;
    app->model.active_screen = 0;
}

static void model_reset_snapshot(ps_snapshot *snap) {
    snap->printer.host[0] = '\0';
    snap->printer.port = 0;
    snap->printer.name[0] = '\0';
    snap->state = PS_PRINT_UNKNOWN;
    snap->hotend.present = false;
    snap->hotend.current_c = 0.0f;
    snap->hotend.target_c = 0.0f;
    snap->bed.present = false;
    snap->bed.current_c = 0.0f;
    snap->bed.target_c = 0.0f;
    snap->chamber.present = false;
    snap->chamber.current_c = 0.0f;
    snap->chamber.target_c = 0.0f;
    snap->progress = 0.0f;
    snap->speed_factor = 0.0f;
    snap->flow_factor = 0.0f;
    snap->print_duration_s = 0;
    snap->estimated_total_s = 0;
    snap->file_position = 0;
    snap->homed_axes = 0;
    snap->host_temp.present = false;
    snap->host_temp.current_c = 0.0f;
    snap->mcu_temp.present = false;
    snap->mcu_temp.current_c = 0.0f;
    snap->mcu_temp_priority = 0;
    snap->fan.present = false;
    snap->fan.percent = 0.0f;
    snap->light_present = false;
    snap->light_on = false;
    snap->light_percent = 0;
    snap->z_offset_present = false;
    snap->z_offset_mm = 0.0f;
    snap->layers_present = false;
    snap->layer = 0;
    snap->total_layers = 0;
    snap->filament_used_valid = false;
    snap->filament_used_mm = 0.0f;
    snap->excluded_count = 0;
    snap->object_count = 0;
    snap->pressure_advance_valid = false;
    snap->pressure_advance = 0.0f;
    snap->max_accel_valid = false;
    snap->max_accel = 0.0f;
    snap->max_velocity_valid = false;
    snap->max_velocity = 0.0f;
    snap->mesh_valid = false;
    snap->mesh_rows = 0;
    snap->mesh_cols = 0;
    snap->mesh_profile[0] = '\0';
    snap->sequence = 0;
    snap->updated_monotonic_ms = 0;
    snap->filename[0] = '\0';
    snap->message[0] = '\0';
}

static void model_reset_calibration(ps_calibration *cal) {
    cal->seen = false;
    cal->bed_mesh_present = false;
    cal->mesh_min_valid = false;
    cal->mesh_max_valid = false;
    cal->mesh_count_valid = false;
    cal->mesh_min_x = 0.0f;
    cal->mesh_min_y = 0.0f;
    cal->mesh_max_x = 0.0f;
    cal->mesh_max_y = 0.0f;
    cal->probe_count_x = 0;
    cal->probe_count_y = 0;
    cal->mesh_algorithm[0] = '\0';
    cal->input_shaper_present = false;
    cal->shaper_x_valid = false;
    cal->shaper_y_valid = false;
    cal->shaper_type_x[0] = '\0';
    cal->shaper_type_y[0] = '\0';
    cal->shaper_freq_x = 0.0f;
    cal->shaper_freq_y = 0.0f;
    cal->probe_present = false;
    cal->probe_z_valid = false;
    cal->probe_section[0] = '\0';
    cal->probe_z_offset = 0.0f;
    cal->extruder_present = false;
    cal->extruder_control[0] = '\0';
    cal->extruder_pa_valid = false;
    cal->extruder_pa = 0.0f;
    cal->extruder_nozzle_valid = false;
    cal->extruder_nozzle = 0.0f;
    cal->extruder_max_temp_valid = false;
    cal->extruder_max_temp = 0.0f;
    cal->bed_present = false;
    cal->bed_control[0] = '\0';
    cal->bed_pid_valid = false;
    cal->pid_kp = 0.0f;
    cal->pid_ki = 0.0f;
    cal->pid_kd = 0.0f;
    cal->bed_max_temp_valid = false;
    cal->bed_max_temp = 0.0f;
}

static void model_reset_fields(ps_ui_model *m) {
    model_reset_snapshot(&m->snap);
    m->caps.flags = 0;
    m->caps.object_count = 0;
    m->caps.truncated = false;
    m->firmware = PS_FIRMWARE_UNKNOWN;
    m->toolheads = 0;
    model_reset_calibration(&m->cal);

    m->z_offset = 0.0f;
    m->z_offset_valid = false;
    m->layer = 0;
    m->layers = 0;
    m->layers_valid = false;
    m->eta_s = 0;
    m->pid_temp = 0;
    m->pid_target = 0;
    m->mcu_temp_c = 0.0f;
    m->mcu_temp_valid = false;
    m->host_temp_c = 0.0f;
    m->host_temp_valid = false;
    m->light_on = false;
    m->light_valid = false;
    m->fans[0] = 0;
    m->fans[1] = 0;
    m->fans[2] = 0;
    m->fan_count = 0;
    m->fans_valid = false;
    m->current_estimated_s = 0;
    m->current_filament_g = 0.0f;
    m->current_thumbnail[0] = '\0';
    m->current_meta_valid = false;
    m->excluded_count = 0;
    m->object_count = 0;
    m->color_count = 0;
    m->active_color = 0;
    m->alert_count = 0;
    m->file_count = 0;
    m->usb_present = false;
    m->usb_mount[0] = '\0';
    m->usb_file_count = 0;
    m->queue_count = 0;
    m->history_count = 0;
    m->modules = 0;
    m->console_count = 0;
    m->console_seq = 0;
    m->gcode[0] = '\0';
    m->kinematics[0] = '\0';
    m->link_stale = false;
    m->klippy_state[0] = '\0';
    m->klippy_shutdown = false;
    m->generation = 0;
    m->control_enabled = false;
    m->update_pending = 0;
    m->host_pressure = 0;
#if PS_TIER_ID >= 3
    ps_spools_init(&m->spools);
    ps_updates_init(&m->updates);
    ps_power_devices_init(&m->power);
#endif
    ps_diag_init(&m->diag);
}

static struct {
    const ps_app *owner;
    int32_t last_state;
    bool has_state;
    uint32_t pending_s;
} s_maint_tracker;

static void maintenance_reset(const ps_app *app) {
    s_maint_tracker.owner = app;
    s_maint_tracker.last_state = PS_PRINT_UNKNOWN;
    s_maint_tracker.has_state = false;
    s_maint_tracker.pending_s = 0;
}

static int32_t clamp_maint_hours(int32_t value) {
    if (value < 0)
        return 0;
    if (value > 100000)
        return 100000;
    return value;
}

static void add_maintenance_hours(ps_app *app, uint32_t hours) {
    int32_t add = (int32_t)hours;
    int32_t carbon = clamp_maint_hours(app->model.maint_carbon_h + add);
    int32_t nozzle = clamp_maint_hours(app->model.maint_nozzle_h + add);
    int32_t lube = clamp_maint_hours(app->model.maint_lube_h + add);
    app->model.maint_carbon_h = carbon;
    app->model.maint_nozzle_h = nozzle;
    app->model.maint_lube_h = lube;
    (void)ps_setting_set_int(&app->options.settings, PS_SET_MAINT_CARBON_H, carbon);
    (void)ps_setting_set_int(&app->options.settings, PS_SET_MAINT_NOZZLE_H, nozzle);
    (void)ps_setting_set_int(&app->options.settings, PS_SET_MAINT_LUBE_H, lube);
    ps_app_mark_config_dirty(app);
}

void ps_app_model_observe_print(ps_app *app) {
    ps_print_state state;
    if (app == NULL)
        return;
    if (s_maint_tracker.owner != app)
        maintenance_reset(app);
    state = app->model.snap.state;
    if (state == PS_PRINT_COMPLETE && s_maint_tracker.has_state &&
        (s_maint_tracker.last_state == PS_PRINT_PRINTING ||
         s_maint_tracker.last_state == PS_PRINT_PAUSED)) {
        uint32_t duration = app->model.snap.print_duration_s;
        uint64_t total = (uint64_t)s_maint_tracker.pending_s + (uint64_t)duration;
        uint32_t hours = (uint32_t)(total / 3600u);
        s_maint_tracker.pending_s = (uint32_t)(total % 3600u);
        if (hours > 0)
            add_maintenance_hours(app, hours);
    }
    s_maint_tracker.last_state = (int32_t)state;
    s_maint_tracker.has_state = true;
}

static void alert_add(char alerts[PS_UI_ALERTS_MAX][PS_MESSAGE_MAX], uint8_t *count,
                      const char *text) {
    if (text == NULL || text[0] == '\0' || *count >= PS_UI_ALERTS_MAX)
        return;
    for (uint8_t i = 0; i < *count; i++) {
        if (strcmp(alerts[i], text) == 0)
            return;
    }
    snprintf(alerts[*count], PS_MESSAGE_MAX, "%s", text);
    (*count)++;
}

bool ps_app_model_sync_alerts(ps_ui_model *model) {
    char next[PS_UI_ALERTS_MAX][PS_MESSAGE_MAX];
    uint8_t count = 0;
    if (model == NULL)
        return false;
    memset(next, 0, sizeof(next));
    if (model->klippy_shutdown)
        alert_add(next, &count, "Firmware shutdown - restart required");
    if (model->snap.state == PS_PRINT_ERROR) {
        alert_add(next, &count, model->snap.message[0] ? model->snap.message : "Printer error");
    } else if (model->snap.state != PS_PRINT_STANDBY && model->snap.state != PS_PRINT_COMPLETE &&
               model->snap.state != PS_PRINT_CANCELLED && model->snap.message[0] != '\0') {
        alert_add(next, &count, model->snap.message);
    }
    if (model->maint_carbon_h >= 250)
        alert_add(next, &count, "Carbon filter service due");
    if (model->maint_nozzle_h >= 150)
        alert_add(next, &count, "Nozzle inspection due");
    if (model->maint_lube_h >= 300)
        alert_add(next, &count, "Motion lubrication due");
    if (model->alert_count == count && memcmp(model->alerts, next, sizeof(next)) == 0)
        return false;
    memcpy(model->alerts, next, sizeof(next));
    model->alert_count = count;
    return true;
}

void ps_app_model_defaults(ps_app *app) {
    model_reset_fields(&app->model);
    ps_app_model_apply_identity(app);
    maintenance_reset(app);
}

void ps_app_apply_settings_effects(ps_app *app) {
    int32_t rotation = ps_setting_get_int(&app->options.settings, PS_SET_DISPLAY_ROTATE);
    if (rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270) {
        app->options.rotation = rotation;
    }
    ps_app_model_apply_settings(app);
    ps_app_device_sync_settings(app);
    (void)ps_backlight_set(&app->backlight, app->model.backlight);
    if (ps_fbdev_set_rotation(&app->fb, app->model.rotation) && app->display != NULL) {
        lv_display_set_resolution(app->display, app->fb.width, app->fb.height);
    }
    if (app->touch_ready) {
        (void)ps_evdev_set_rotation(&app->touch, app->model.rotation);
        ps_evdev_set_screen(&app->touch, app->fb.width, app->fb.height);
        ps_app_touch_apply_calibration(app, true);
    }
    ps_power_set_auto_sleep(&app->power, app->model.auto_sleep);
    app->power.dim_percent =
        ps_app_clamp_i32(ps_setting_get_int(&app->options.settings, PS_SET_DIM_LEVEL), 0, 100);
    if (app->session_ready) {
        int32_t seconds = app->model.network_timeout > 0 ? app->model.network_timeout : 5;
        app->session.timeouts.total_ms = (uint32_t)seconds * 1000u;
        ps_session_set_auto_reconnect(&app->session, app->model.auto_reconnect);
    }
    app->ui_refresh_pending = true;
}
