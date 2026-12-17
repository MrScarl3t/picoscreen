/*
 * Purpose: Runs the production single-threaded poll() loop for PicoScreen.
 * Ownership: Owns the framebuffer, touch fd, backlight, session, LVGL, and UI.
 * Threading: One thread; signals only latch a stop and write the self-pipe.
 * Lifetime: Everything closes before return; the context is static and reused.
 * Related: app/ps_app_internal.h, app/ps_app_sync.h, platform headers.
 */
#include "app/ps_app_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "app/ps_app_bench.h"
#include "app/ps_app_sync.h"
#include "config/ps_cfg.h"
#include "config/ps_policy.h"
#include "config/ps_printers.h"
#include "core/ps_time.h"
#include "ps_mock.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_policy.h"
#include "ui/screens/ps_wizard.h"

static ps_app s_app;
static int s_wake_fd = -1;
static volatile sig_atomic_t s_stop_requested = 0;

ps_err_t ps_app_session_switch(ps_app *app, const char *url);

bool ps_app_stop_requested(void) {
    return s_stop_requested != 0;
}

void ps_app_request_stop(void) {
    ssize_t ignored;
    s_stop_requested = 1;
    if (s_wake_fd >= 0) {
        ignored = write(s_wake_fd, "x", 1);
        (void)ignored;
    }
}

static int32_t clamp_i32(int32_t value, int32_t low, int32_t high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

static const char *const k_language_codes[] = {"en", "nl", "de", "fr", "es"};

static int32_t language_index(const char *code) {
    size_t index;
    for (index = 0; index < sizeof(k_language_codes) / sizeof(k_language_codes[0]); index++) {
        if (code != NULL && strcmp(code, k_language_codes[index]) == 0) {
            return (int32_t)index;
        }
    }
    return 0;
}

static const char *language_code(int32_t index) {
    index = clamp_i32(index, 0, 4);
    return k_language_codes[index];
}

static void mark_config_dirty(ps_app *app) {
    if (app == NULL || app->bench || app->options.config_path[0] == '\0') {
        return;
    }
    app->config_dirty = true;
    app->config_save_due_ms = ps_now_ms() + PS_APP_CONFIG_SAVE_DEBOUNCE_MS;
}

static bool save_config_now(ps_app *app) {
    if (app == NULL || app->bench || app->options.config_path[0] == '\0') {
        return false;
    }
    if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
        app->config_dirty = false;
        app->config_save_due_ms = 0;
        return true;
    }
    mark_config_dirty(app);
    return false;
}

static bool backup_path(const char *config_path, const char *suffix, char *out, size_t cap) {
    int written;
    if (config_path == NULL || config_path[0] == '\0') {
        return false;
    }
    written = snprintf(out, cap, "%s%s", config_path, suffix);
    return written >= 0 && (size_t)written < cap && (size_t)written < 192u;
}

static int read_text_file(const char *path, char *buffer, size_t capacity, size_t *length) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    size_t used = 0;
    char extra;
    ssize_t got;
    if (fd < 0) {
        return -1;
    }
    while (used < capacity) {
        got = read(fd, buffer + used, capacity - used);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            (void)close(fd);
            return -1;
        }
        if (got == 0) {
            (void)close(fd);
            *length = used;
            return 0;
        }
        used += (size_t)got;
    }
    while ((got = read(fd, &extra, 1)) < 0 && errno == EINTR) {
    }
    (void)close(fd);
    if (got > 0) {
        return -2;
    }
    if (got < 0) {
        return -1;
    }
    *length = used;
    return 0;
}

static void model_apply_settings(ps_app *app) {
    const ps_settings *settings = &app->options.settings;
    int32_t theme = ps_setting_get_int(settings, PS_SET_THEME_MODE);
    app->model.theme = theme == 1 ? M3E_MODE_LIGHT : M3E_MODE_DARK;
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
        (uint8_t)clamp_i32(ps_setting_get_int(settings, PS_SET_FILE_LAYOUT), 0, 3);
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

static void model_apply_identity(ps_app *app) {
    model_apply_settings(app);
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

static void model_defaults(ps_app *app) {
    model_reset_fields(&app->model);
    model_apply_identity(app);
}

static void apply_settings_effects(ps_app *app) {
    int32_t rotation = ps_setting_get_int(&app->options.settings, PS_SET_DISPLAY_ROTATE);
    if (rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270) {
        app->options.rotation = rotation;
    }
    model_apply_settings(app);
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
        clamp_i32(ps_setting_get_int(&app->options.settings, PS_SET_DIM_LEVEL), 0, 100);
    if (app->session_ready) {
        ps_session_set_auto_reconnect(&app->session, app->model.auto_reconnect);
    }
    app->ui_refresh_pending = true;
}

static void theme_changed(m3e_mode_t mode, uint32_t seed, void *user) {
    ps_app *app = (ps_app *)user;
    if (app == NULL || !ps_policy_allow_theme_edit()) {
        return;
    }
    /* Keep the authoritative app model and settings in sync with a live UI
     * toggle; otherwise the next status update would revert the palette. */
    app->model.theme = mode;
    app->model.seed = seed ? seed : 0x3B82F6u;
    (void)ps_setting_set_int(&app->options.settings, PS_SET_THEME_MODE,
                             mode == M3E_MODE_LIGHT ? 1 : 0);
    (void)ps_setting_set_color(&app->options.settings, PS_SET_SEED_COLOR, app->model.seed);
    (void)save_config_now(app);
}

static size_t cfg_preview_cb(char *out, size_t cap, void *user) {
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

static bool cfg_get_cb(const char *key, char *out, size_t cap, void *user) {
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
        return false;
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
            written = snprintf(out, cap, "%ld.%ld", (long)(tenths / 10), (long)(tenths % 10));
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

void ps_app_touch_apply_calibration(ps_app *app, bool clear_invalid) {
    ps_touch_cal cal;
    if (app == NULL || !app->touch_ready) {
        return;
    }
    cal.min_x = ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MIN_X);
    cal.max_x = ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MAX_X);
    cal.min_y = ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MIN_Y);
    cal.max_y = ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MAX_Y);
    if (cal.max_x > cal.min_x && cal.max_y > cal.min_y) {
        (void)ps_evdev_set_calibration(&app->touch, &cal);
    } else if (clear_invalid) {
        (void)ps_evdev_set_calibration(&app->touch, NULL);
    }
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
    if (id >= PS_SET_COUNT || !ps_policy_setting_key_allowed(key)) {
        return false;
    }
    why[0] = '\0';
    if (ps_setting_parse_text(&app->options.settings, id, value, why, sizeof(why)) != PS_OK) {
        return false;
    }
    mark_config_dirty(app);
    if (id == PS_SET_THEME_MODE || id == PS_SET_SEED_COLOR) {
        model_apply_settings(app);
        app->ui_refresh_pending = true;
    }
    if (id == PS_SET_SCREEN_DIAGONAL_IN) {
        model_apply_settings(app);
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

static bool cfg_set_cb(const char *key, const char *value, void *user) {
    return ps_app_cfg_set((ps_app *)user, key, value);
}

static bool cfg_reset_cb(const char *key, void *user) {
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
    if (id >= PS_SET_COUNT || !ps_policy_setting_key_allowed(key)) {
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
    mark_config_dirty(app);
    model_apply_settings(app);
    if (id == PS_SET_TOUCH_MIN_X || id == PS_SET_TOUCH_MAX_X || id == PS_SET_TOUCH_MIN_Y ||
        id == PS_SET_TOUCH_MAX_Y) {
        ps_app_touch_apply_calibration(app, true);
    }
    app->ui_refresh_pending = true;
    return true;
}

static bool config_export(ps_app *app) {
    char path[256];
    if (app == NULL || app->bench || !ps_policy_allow_config_ui() ||
        app->options.config_path[0] == '\0') {
        return false;
    }
    if (!backup_path(app->options.config_path, ".export", path, sizeof(path))) {
        return false;
    }
    if (ps_cfg_save(app->options.config_path, &app->options.settings) != PS_OK) {
        return false;
    }
    app->config_dirty = false;
    app->config_save_due_ms = 0;
    return ps_cfg_save(path, &app->options.settings) == PS_OK;
}

static void preserve_locked_settings(ps_settings *target, const ps_settings *before) {
    for (int32_t id = 0; id < (int32_t)PS_SET_COUNT; id++) {
        if (ps_policy_setting_locked((ps_setting_id)id)) {
            target->values[id] = before->values[id];
        }
    }
    if (!ps_policy_allow_dev_mode()) {
        (void)ps_setting_set_bool(target, PS_SET_DEV_MODE, false);
    }
}

static bool config_import(ps_app *app) {
    static char text[PS_CFG_MAX_BYTES];
    char path[256];
    char previous[256];
    size_t length = 0;
    ps_settings imported;
    ps_settings before;
    ps_cfg_error error;
    if (app == NULL || app->bench || !ps_policy_allow_config_ui() ||
        app->options.config_path[0] == '\0') {
        return false;
    }
    if (!backup_path(app->options.config_path, ".export", path, sizeof(path))) {
        return false;
    }
    if (read_text_file(path, text, sizeof(text), &length) != 0 || length == 0 ||
        length > PS_CFG_MAX_BYTES) {
        return false;
    }
    if (ps_cfg_parse(text, length, &imported, &error) != PS_OK) {
        return false;
    }
    if (!backup_path(app->options.config_path, ".pre-restore", previous, sizeof(previous))) {
        return false;
    }
    if (ps_cfg_save(previous, &app->options.settings) != PS_OK) {
        return false;
    }
    before = app->options.settings;
    preserve_locked_settings(&imported, &before);
    app->options.settings = imported;
    apply_settings_effects(app);
    if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
        app->config_dirty = false;
        app->config_save_due_ms = 0;
    } else {
        mark_config_dirty(app);
    }
    ps_ui_set_model(&app->model);
    return true;
}

static bool config_reset(ps_app *app) {
    char path[256];
    ps_settings before;
    if (app == NULL || app->bench || !ps_policy_allow_config_ui() ||
        app->options.config_path[0] == '\0') {
        return false;
    }
    if (!backup_path(app->options.config_path, ".pre-reset", path, sizeof(path))) {
        return false;
    }
    if (ps_cfg_save(path, &app->options.settings) != PS_OK) {
        return false;
    }
    before = app->options.settings;
    ps_settings_defaults(&app->options.settings);
    preserve_locked_settings(&app->options.settings, &before);
    apply_settings_effects(app);
    if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
        app->config_dirty = false;
        app->config_save_due_ms = 0;
    } else {
        mark_config_dirty(app);
    }
    ps_ui_set_model(&app->model);
    return true;
}

static void update_sheet_offset(ps_app *app, ps_setting_id id, uint8_t index, int32_t value) {
    int32_t offset = clamp_i32(value, -5000, 5000);
    if (ps_setting_set_int(&app->options.settings, id, offset) != PS_OK) {
        return;
    }
    app->model.sheet_offsets_milli[index] = offset;
    mark_config_dirty(app);
    app->ui_refresh_pending = true;
}

static void setting_changed(ps_ui_setting_kind kind, int32_t value, void *user) {
    ps_app *app = (ps_app *)user;
    const char *policy_key = ps_ui_setting_policy_key(kind);
    if (app == NULL || (policy_key != NULL && !ps_policy_setting_key_allowed(policy_key))) {
        return;
    }
    if (kind == PS_UI_SETTING_DEV_MODE && !ps_policy_allow_dev_mode()) {
        return;
    }
    if ((kind == PS_UI_SETTING_EXPORT_CONFIG || kind == PS_UI_SETTING_RESTORE_CONFIG ||
         kind == PS_UI_SETTING_RESET_CONFIG) &&
        !ps_policy_allow_config_ui()) {
        return;
    }
    if (kind == PS_UI_SETTING_MARK_SERVICED) {
        int32_t which = value < 0 ? 0 : (value > 2 ? 2 : value);
        const char *key = which == 0   ? "maintenance.carbon_filter_hours"
                          : which == 1 ? "maintenance.nozzle_inspection_hours"
                                       : "maintenance.motion_lubrication_hours";
        if (!ps_policy_setting_key_allowed(key)) {
            return;
        }
    }
    switch (kind) {
    case PS_UI_SETTING_BACKLIGHT: {
        int32_t level = clamp_i32(value, 0, 100);
        if (ps_setting_set_int(&app->options.settings, PS_SET_BACKLIGHT, level) != PS_OK) {
            return;
        }
        app->model.backlight = level;
        (void)ps_backlight_set(&app->backlight, level);
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_ROTATION: {
        int32_t rotation = value;
        if (rotation != 0 && rotation != 90 && rotation != 180 && rotation != 270) {
            return;
        }
        if (ps_setting_set_int(&app->options.settings, PS_SET_DISPLAY_ROTATE, rotation) != PS_OK) {
            return;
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
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_SCREEN_DIAGONAL: {
        int32_t tenths = value;
        if (tenths != 0 && tenths != 35 && tenths != 43 && tenths != 50 && tenths != 70) {
            return;
        }
        if (ps_setting_set_int(&app->options.settings, PS_SET_SCREEN_DIAGONAL_IN, tenths) !=
            PS_OK) {
            return;
        }
        app->model.screen_diagonal_tenths = tenths;
        ps_app_device_set_diagonal(app, tenths);
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_AUTO_SLEEP: {
        int32_t seconds = clamp_i32(value, 0, 3600);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AUTO_SLEEP, seconds) != PS_OK) {
            return;
        }
        app->model.auto_sleep = seconds;
        ps_power_set_auto_sleep(&app->power, seconds);
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_MOTION_LEVEL: {
        int32_t level = clamp_i32(value, 0, 2);
        if (ps_setting_set_int(&app->options.settings, PS_SET_MOTION_LEVEL, level) != PS_OK) {
            return;
        }
        app->model.motion_level = level;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_FONT: {
        int32_t font = clamp_i32(value, 0, 4);
        if (ps_setting_set_int(&app->options.settings, PS_SET_FONT, font) != PS_OK) {
            return;
        }
        app->model.font = font;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_MOTION_SPEED: {
        int32_t speed = clamp_i32(value, 50, 200);
        if (ps_setting_set_int(&app->options.settings, PS_SET_MOTION_SPEED, speed) != PS_OK) {
            return;
        }
        app->model.motion_speed = speed;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_SLEEP_DURING_PRINT: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_SLEEP_DURING_PRINT, enabled) !=
            PS_OK) {
            return;
        }
        app->model.sleep_during_print = enabled;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_AMBIENT_MODE: {
        int32_t mode = clamp_i32(value, 0, 2);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AMBIENT_MODE, mode) != PS_OK) {
            return;
        }
        app->model.ambient_mode = mode;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_AMBIENT_BRIGHTNESS: {
        int32_t brightness = clamp_i32(value, 10, 100);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AMBIENT_BRIGHTNESS, brightness) !=
            PS_OK) {
            return;
        }
        app->model.ambient_brightness = brightness;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_AMBIENT_CONTENT: {
        int32_t content = clamp_i32(value, 0, 1);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AMBIENT_CONTENT, content) != PS_OK) {
            return;
        }
        app->model.ambient_content = content;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_AMBIENT_PIXEL_SHIFT: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_AMBIENT_PIXEL_SHIFT, enabled) !=
            PS_OK) {
            return;
        }
        app->model.ambient_pixel_shift = enabled;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_ESTOP_MODE: {
        int32_t mode = clamp_i32(value, 0, 2);
        if (ps_setting_set_int(&app->options.settings, PS_SET_ESTOP_MODE, mode) != PS_OK) {
            return;
        }
        app->model.estop_mode = mode;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_TOUCH_LOCK_HOLD: {
        int32_t hold = clamp_i32(value, 100, 5000);
        if (ps_setting_set_int(&app->options.settings, PS_SET_TOUCH_LOCK_HOLD_MS, hold) != PS_OK) {
            return;
        }
        app->model.touch_lock_hold_ms = hold;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_FAULT_ATTENTION: {
        int32_t mode = clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_FAULT_ATTENTION, mode) != PS_OK) {
            return;
        }
        app->model.fault_attention = mode;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_LOG_LEVEL: {
        int32_t level = clamp_i32(value, 0, 4);
        if (ps_setting_set_int(&app->options.settings, PS_SET_LOG_LEVEL, level) != PS_OK) {
            return;
        }
        app->model.log_level = level;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_LANGUAGE: {
        int32_t index = clamp_i32(value, 0, 4);
        if (ps_setting_set_string(&app->options.settings, PS_SET_LANGUAGE, language_code(index)) !=
            PS_OK) {
            return;
        }
        app->model.language = index;
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_AUTO_RECONNECT: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_AUTO_RECONNECT, enabled) != PS_OK) {
            return;
        }
        app->model.auto_reconnect = enabled;
        if (app->session_ready) {
            ps_session_set_auto_reconnect(&app->session, enabled);
        }
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_FIRST_RUN_COMPLETE: {
        bool complete = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_FIRST_RUN_COMPLETE, complete) !=
            PS_OK) {
            return;
        }
        app->model.first_run_complete = complete;
        (void)save_config_now(app);
        break;
    }
#if !PS_OEM_LOCK_DEV
    case PS_UI_SETTING_DEV_MODE: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_DEV_MODE, enabled) != PS_OK) {
            return;
        }
        app->model.dev_mode = enabled && ps_policy_allow_dev_mode();
        mark_config_dirty(app);
        ps_ui_set_model(&app->model);
        app->ui_refresh_pending = true;
        break;
    }
#endif
    case PS_UI_SETTING_PROFILE: {
        int32_t profile = clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_PROFILE, profile) != PS_OK) {
            return;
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
            (void)ps_setting_set_bool(&app->options.settings, PS_SET_SHOW_GRAPH, show_graph);
            (void)ps_setting_set_bool(&app->options.settings, PS_SET_ANIMATIONS, animations);
            (void)ps_setting_set_bool(&app->options.settings, PS_SET_THUMBNAILS, thumbnails);
            (void)ps_setting_set_int(&app->options.settings, PS_SET_GRAPH_HISTORY_PTS, graph_pts);
            (void)ps_setting_set_int(&app->options.settings, PS_SET_POLL_RATE_HZ, poll_hz);
            (void)ps_setting_set_bool(&app->options.settings, PS_SET_BED_MESH_3D, bed_mesh);
            (void)ps_setting_set_bool(&app->options.settings, PS_SET_SHAPER_GRAPH, shaper);
            (void)ps_setting_set_bool(&app->options.settings, PS_SET_LOW_POWER_POLL, low_power);
            (void)ps_module_set(&app->options.settings, PS_MODULE_CAMERA, camera);
            app->model.show_graph = show_graph;
            app->model.animations = animations;
            app->model.thumbnails = thumbnails;
            app->model.graph_history_pts = graph_pts;
            app->model.poll_rate_hz = poll_hz;
        }
        mark_config_dirty(app);
        ps_ui_set_model(&app->model);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_SHOW_GRAPH: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_SHOW_GRAPH, enabled) != PS_OK) {
            return;
        }
        app->model.show_graph = enabled;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_OVERVIEW_MODE: {
        int32_t mode = clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_OVERVIEW_MODE, mode) != PS_OK) {
            return;
        }
        app->model.overview_mode = mode;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_GRAPH_HISTORY_PTS: {
        int32_t points = clamp_i32(value, 10, 600);
        if (ps_setting_set_int(&app->options.settings, PS_SET_GRAPH_HISTORY_PTS, points) != PS_OK) {
            return;
        }
        app->model.graph_history_pts = points;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_THUMBNAILS: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_THUMBNAILS, enabled) != PS_OK) {
            return;
        }
        app->model.thumbnails = enabled;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_FILE_LAYOUT: {
        int32_t layout = clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_FILE_LAYOUT, layout) != PS_OK) {
            return;
        }
        app->model.file_layout = (uint8_t)layout;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_ANIMATIONS: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_ANIMATIONS, enabled) != PS_OK) {
            return;
        }
        app->model.animations = enabled;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_POLL_RATE_HZ: {
        int32_t rate = clamp_i32(value, 1, 30);
        if (ps_setting_set_int(&app->options.settings, PS_SET_POLL_RATE_HZ, rate) != PS_OK) {
            return;
        }
        app->model.poll_rate_hz = rate;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_CHANGED_ONLY: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_CHANGED_ONLY, enabled) != PS_OK) {
            return;
        }
        app->model.changed_only = enabled;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_CONSOLE_LIMIT: {
        int32_t limit = clamp_i32(value, 0, 1000);
        if (ps_setting_set_int(&app->options.settings, PS_SET_CONSOLE_LIMIT, limit) != PS_OK) {
            return;
        }
        app->model.console_limit = limit;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_DEBUG_OVERLAY: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_DEBUG_OVERLAY, enabled) != PS_OK) {
            return;
        }
        app->model.debug_overlay = enabled;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_TOUCH_TARGETS: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_TOUCH_TARGETS, enabled) != PS_OK) {
            return;
        }
        app->model.touch_targets = enabled;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_ACTIVE_SHEET: {
        int32_t sheet = clamp_i32(value, 0, 3);
        if (ps_setting_set_int(&app->options.settings, PS_SET_ACTIVE_SHEET, sheet) != PS_OK) {
            return;
        }
        app->model.active_sheet = sheet;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_SHEET_OFFSET_0:
        update_sheet_offset(app, PS_SET_SHEET_OFFSET_0, 0, value);
        break;
    case PS_UI_SETTING_SHEET_OFFSET_1:
        update_sheet_offset(app, PS_SET_SHEET_OFFSET_1, 1, value);
        break;
    case PS_UI_SETTING_SHEET_OFFSET_2:
        update_sheet_offset(app, PS_SET_SHEET_OFFSET_2, 2, value);
        break;
    case PS_UI_SETTING_SHEET_OFFSET_3:
        update_sheet_offset(app, PS_SET_SHEET_OFFSET_3, 3, value);
        break;
    case PS_UI_SETTING_MPC_FAN_BREAKPOINTS: {
        int32_t points = clamp_i32(value, 0, 7);
        if (ps_setting_set_int(&app->options.settings, PS_SET_MPC_FAN_BREAKPOINTS, points) !=
            PS_OK) {
            return;
        }
        app->model.mpc_fan_breakpoints = points;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_MPC_AMBIENT_SENSOR: {
        bool enabled = value != 0;
        if (ps_setting_set_bool(&app->options.settings, PS_SET_MPC_AMBIENT_SENSOR, enabled) !=
            PS_OK) {
            return;
        }
        app->model.mpc_ambient_sensor = enabled;
        mark_config_dirty(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_RETRY_DELAY: {
        int32_t seconds = clamp_i32(value, 1, 120);
        if (ps_setting_set_int(&app->options.settings, PS_SET_NETWORK_TIMEOUT, seconds) != PS_OK) {
            return;
        }
        app->model.network_timeout = seconds;
        if (app->session_ready) {
            app->session.timeouts.total_ms = (uint32_t)seconds * 1000u;
        }
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_RECONNECT: {
        if (!app->session_ready || !app->session.started) {
            break;
        }
        ps_ui_events_record("Reconnect requested", "Retrying Moonraker connection");
        ps_session_reconnect(&app->session, ps_now_ms());
        app->model.link_state = PS_LINK_DISCONNECTED;
        app->model.link_stale = false;
        app->link_seen = PS_LINK_DISCONNECTED;
        app->stale_seen = false;
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_MARK_SERVICED: {
        int32_t which = clamp_i32(value, 0, 2);
        ps_setting_id id;
        const char *detail;
        int32_t *field;
        if (which == 0) {
            id = PS_SET_MAINT_CARBON_H;
            detail = "Carbon filter serviced";
            field = &app->model.maint_carbon_h;
        } else if (which == 1) {
            id = PS_SET_MAINT_NOZZLE_H;
            detail = "Nozzle inspection serviced";
            field = &app->model.maint_nozzle_h;
        } else {
            id = PS_SET_MAINT_LUBE_H;
            detail = "Motion lubrication serviced";
            field = &app->model.maint_lube_h;
        }
        (void)ps_setting_set_int(&app->options.settings, id, 0);
        *field = 0;
        ps_ui_events_record("Maintenance", detail);
        (void)save_config_now(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_ACK_EVENTS:
        ps_ui_events_acknowledge_all();
        app->ui_refresh_pending = true;
        break;
    case PS_UI_SETTING_EXPORT_CONFIG:
        if (config_export(app)) {
            ps_ui_events_record("Preferences exported", "Settings export saved");
        } else {
            ps_ui_events_record("Export failed", "Settings export could not be saved");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_SETTING_RESTORE_CONFIG:
        if (config_import(app)) {
            ps_ui_events_record("Preferences restored", "Settings restored from export");
        } else {
            ps_ui_events_record("Restore failed", "Export file missing or invalid");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_SETTING_RESET_CONFIG:
        if (config_reset(app)) {
            ps_ui_events_record("Preferences reset", "UI preferences restored to defaults");
        } else {
            ps_ui_events_record("Reset failed", "Settings backup could not be saved");
        }
        app->ui_refresh_pending = true;
        break;
    default:
        break;
    }
}

static bool eject_usb(ps_app *app) {
    if (!app->usb_mount.present || app->usb_mount.mount[0] == '\0') {
        return false;
    }
    if (ps_usb_unmount(app->usb_mount.mount) != PS_OK) {
        return false;
    }
    app->usb_mount.present = false;
    app->usb_mount.inserted = false;
    app->usb_mount.mount[0] = '\0';
    app->model.usb_present = false;
    app->model.usb_mount[0] = '\0';
    app->model.usb_file_count = 0;
    memset(app->model.usb_files, 0, sizeof(app->model.usb_files));
    app->ui_refresh_pending = true;
    return true;
}

static void action_requested(ps_ui_action action, int32_t arg, void *user) {
    ps_app *app = (ps_app *)user;
    if (app == NULL) {
        return;
    }
    if ((action == PS_UI_ACTION_EXPORT_SETTINGS || action == PS_UI_ACTION_IMPORT_SETTINGS ||
         action == PS_UI_ACTION_RESET_SETTINGS) &&
        !ps_policy_allow_config_ui()) {
        return;
    }
    if (action == PS_UI_ACTION_OPEN_SETUP_WIZARD && !ps_policy_allow_wizard()) {
        return;
    }
    if (action == PS_UI_ACTION_PRINTER_SWITCH && !ps_policy_allow_printers_edit()) {
        return;
    }
    switch (action) {
    case PS_UI_ACTION_RECONNECT:
        if (app->session_ready && app->session.started) {
            ps_ui_events_record("Reconnect requested", "Retrying Moonraker connection");
            ps_session_reconnect(&app->session, ps_now_ms());
            app->model.link_state = PS_LINK_DISCONNECTED;
            app->model.link_stale = false;
            app->link_seen = PS_LINK_DISCONNECTED;
            app->stale_seen = false;
            app->ui_refresh_pending = true;
        }
        break;
    case PS_UI_ACTION_EXPORT_SETTINGS:
        if (config_export(app)) {
            ps_ui_events_record("Preferences exported", "Settings export saved");
        } else {
            ps_ui_events_record("Export failed", "Settings export could not be saved");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_IMPORT_SETTINGS:
        if (config_import(app)) {
            ps_ui_events_record("Preferences restored", "Settings restored from export");
        } else {
            ps_ui_events_record("Restore failed", "Export file missing or invalid");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_RESET_SETTINGS:
        if (config_reset(app)) {
            ps_ui_events_record("Preferences reset", "UI preferences restored to defaults");
        } else {
            ps_ui_events_record("Reset failed", "Settings backup could not be saved");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_OPEN_SETUP_WIZARD:
        if (!ps_wizard_open()) {
            ps_ui_toast_show("Setup wizard could not be opened.", 2500, false);
        }
        break;
    case PS_UI_ACTION_SAVE_CONFIG:
        (void)save_config_now(app);
        break;
    case PS_UI_ACTION_PRINTER_SWITCH: {
        char url[192];
        const ps_printer_profile *profile;
        ps_err_t result;
        if (arg < 0 || (size_t)arg >= ps_printers_count()) {
            ps_ui_toast_show("Printer profile unavailable.", 2500, true);
            break;
        }
        profile = ps_printers_at((size_t)arg);
        if (profile == NULL || !ps_printers_url((size_t)arg, url, sizeof(url)) ||
            strlen(url) >= PS_SETTING_STRING_MAX) {
            ps_ui_toast_show("Printer profile is invalid.", 2500, true);
            break;
        }
        if (ps_printers_activate((size_t)arg, url, sizeof(url)) != PS_OK) {
            ps_ui_toast_show("Printer profile could not be saved.", 2500, true);
            break;
        }
        (void)snprintf(app->options.url, sizeof(app->options.url), "%s", url);
        if (ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL, url) != PS_OK) {
            ps_ui_toast_show("Printer URL is too long.", 2500, true);
            break;
        }
        (void)save_config_now(app);
        result = ps_app_session_switch(app, url);
        ps_app_caps_apply_model(app);
        if (result == PS_OK) {
            ps_ui_events_record("Printer switched", profile->name);
        } else {
            ps_ui_events_record("Printer switch failed", ps_err_name(result));
            ps_ui_toast_show("Moonraker URL is invalid.", 2500, true);
        }
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_ACTION_EJECT_USB:
        if (eject_usb(app)) {
            ps_ui_set_model(&app->model);
            ps_ui_events_record("USB ejected", "Storage can be safely removed");
        } else {
            ps_ui_toast_show("USB could not be ejected.", 2500, true);
        }
        break;
    default:
        break;
    }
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

void ps_app_touch_disable(ps_app *app) {
    ps_evdev_close(&app->touch);
    app->touch_ready = false;
    app->touch_last.pressed = false;
    app->touch_last.raw_x = 0;
    app->touch_last.raw_y = 0;
    app->touch_down = false;
    app->last_touch_ms = ps_now_ms() - PS_APP_TOUCH_ACTIVE_MS;
    app->touch_count = 0;
    app->touch_head = 0;
    app->touch_tail = 0;
}

static bool open_pipe(ps_app *app) {
    if (pipe(app->wake_fds) != 0) {
        return false;
    }
    if (fcntl(app->wake_fds[0], F_SETFL, O_NONBLOCK) != 0 ||
        fcntl(app->wake_fds[1], F_SETFL, O_NONBLOCK) != 0 ||
        fcntl(app->wake_fds[0], F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(app->wake_fds[1], F_SETFD, FD_CLOEXEC) != 0) {
        close(app->wake_fds[0]);
        close(app->wake_fds[1]);
        app->wake_fds[0] = -1;
        app->wake_fds[1] = -1;
        return false;
    }
    s_wake_fd = app->wake_fds[1];
    return true;
}

static void close_pipe(ps_app *app) {
    if (app->wake_fds[0] >= 0) {
        close(app->wake_fds[0]);
    }
    if (app->wake_fds[1] >= 0) {
        close(app->wake_fds[1]);
    }
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
    s_wake_fd = -1;
}

static void app_reset_runtime(ps_app *app) {
    memset(&app->device_cfg, 0, sizeof(app->device_cfg));
    app->device_cfg_path[0] = '\0';
    app->device_cfg_ready = false;
    memset(&app->fb, 0, sizeof(app->fb));
    app->fb.fd = -1;
    app->touch.fd = -1;
    app->touch_ready = false;
    app->backlight.fd = -1;
    app->backlight.max_value = 0;
    app->backlight.percent = 0;
    app->backlight.applied = 0;
    app->backlight.path[0] = '\0';
    app->display = NULL;
    app->indev = NULL;
    app->draw_buf = NULL;
    app->session_ready = false;
    ps_usb_mount_init(&app->usb_mount);
    app->next_usb_poll_ms = 0;
    ps_http_async_reset(&app->files.job);
    ps_http_async_reset(&app->usb.job);
#if PS_TIER_ID >= 3
    ps_http_async_reset(&app->spools.job);
#endif
#if PS_TIER_ID >= 3
    ps_http_async_reset(&app->updates.job);
#endif
    app->next_diag_ms = 0;
    app->sequence = 0;
    app->link_seen = 0;
    app->stale_seen = false;
    app->touch_last = (ps_app_touch_sample){0};
    app->touch_down = false;
    app->last_touch_ms = 0;
    app->display_dark = false;
    app->display_brightness = 0;
    app->display_brightness_valid = false;
    app->console_seeded = false;
    app->console_retry_ms = 0;
    ps_http_async_reset(&app->console_job);
    ps_http_response_reset(&app->console_resp);
    app->kinematics_seeded = false;
    app->kinematics_retry_ms = 0;
    app->kinematics_path = 0;
    ps_http_async_reset(&app->kinematics_job);
    ps_http_response_reset(&app->kinematics_resp);
    app->calibration_seeded = false;
    app->calibration_retry_ms = 0;
    app->calibration_path = 0;
    ps_http_async_reset(&app->calibration_job);
    ps_http_response_reset(&app->calibration_resp);
    app->touch_head = 0;
    app->touch_tail = 0;
    app->touch_count = 0;
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
    app->wake_ready = false;
    app->started_ms = 0;
    app->deadline_ms = 0;
    app->flushes = 0;
    app->bench = false;
    app->config_dirty = false;
    app->config_save_due_ms = 0;
    app->ui_refresh_pending = false;
    app->ui_model_hash = 0;
    app->ui_model_hash_valid = false;
}

ps_err_t ps_app_run(const ps_app_options *options) {
    ps_app *app = &s_app;
    ps_err_t result = PS_OK;
    bool lv_ready = false;
    if (options == NULL) {
        return PS_ERR_INVALID;
    }
    {
        ps_err_t policy_result = options->policy_path[0] != '\0'
                                     ? ps_policy_load(options->policy_path)
                                     : ps_policy_load_default(options->config_path);
        if (policy_result != PS_OK) {
            fprintf(stderr, "picoscreen: policy unavailable (%s); using unlocked defaults\n",
                    ps_err_name(policy_result));
        }
    }
    app_reset_runtime(app);
    app->options = *options;
    app->bench = options->bench_seconds > 0;
    s_stop_requested = 0;
    if (!open_pipe(app)) {
        return PS_ERR_IO;
    }
    if (!app->bench) {
        if (ps_app_device_prepare(app)) {
            mark_config_dirty(app);
        }
    }
    if (app->bench) {
        int32_t rotation = app->options.rotation;
        int32_t phys_w =
            (rotation == 90 || rotation == 270) ? app->options.height : app->options.width;
        int32_t phys_h =
            (rotation == 90 || rotation == 270) ? app->options.width : app->options.height;
        result = ps_fbdev_open_memory_ex(&app->fb, phys_w, phys_h, 16, rotation);
    } else {
        result = ps_fbdev_open(&app->fb, app->options.fb_path, app->options.rotation);
    }
    if (result != PS_OK) {
        fprintf(stderr, "picoscreen: framebuffer unavailable: %s\n", ps_err_name(result));
        close_pipe(app);
        return result;
    }
    if (!app->bench) {
        result = ps_evdev_open(&app->touch, app->options.touch_path, app->options.rotation);
        if (result == PS_OK) {
            app->touch_ready = true;
            ps_evdev_set_screen(&app->touch, app->fb.width, app->fb.height);
            ps_app_touch_apply_calibration(app, false);
        } else {
            fprintf(stderr, "picoscreen: touch unavailable: %s\n", ps_err_name(result));
            result = PS_OK;
        }
        {
            const char *backlight_path =
                app->device_cfg.backlight_path[0] != '\0' ? app->device_cfg.backlight_path : NULL;
            if (ps_backlight_open(&app->backlight, backlight_path,
                                  ps_setting_get_int(&app->options.settings, PS_SET_BACKLIGHT)) !=
                PS_OK) {
                fprintf(stderr, "picoscreen: backlight unavailable; continuing without dimming\n");
            }
        }
        ps_app_device_sync(app);
    }
    ps_power_init(&app->power,
                  app->bench ? 0 : ps_setting_get_int(&app->options.settings, PS_SET_AUTO_SLEEP),
                  ps_setting_get_int(&app->options.settings, PS_SET_DIM_LEVEL));

    lv_init();
    lv_ready = true;
    result = ps_app_display_init(app);
    if (result != PS_OK) {
        fprintf(stderr, "picoscreen: display init failed: %s\n", ps_err_name(result));
        goto cleanup;
    }
    if (app->touch_ready) {
        ps_app_indev_init(app);
    }
    model_defaults(app);
    if (options->config_path[0] != '\0') {
        ps_err_t printers_result =
            ps_printers_init(options->config_path, app->options.url, "Moonraker");
        if (printers_result != PS_OK) {
            fprintf(stderr, "picoscreen: printer profiles unavailable: %s\n",
                    ps_err_name(printers_result));
        }
    }
    if (!app->bench) {
        ps_app_caps_apply_model(app);
    }
    if (app->bench) {
        ps_mock_fill(&app->model, false, true);
        model_apply_identity(app);
    }
    if (options->url[0] != '\0' && (!app->bench || ps_app_loopback_url(options->url))) {
        if (ps_app_session_open(app) != PS_OK) {
            fprintf(stderr, "picoscreen: unsupported Moonraker URL; continuing offline\n");
        }
    } else {
        ps_ui_intent_set_control(false);
    }
    if (!app->bench) {
        ps_app_caps_apply_model(app);
    }
    ps_app_files_init(&app->files, options, !app->bench);
    ps_app_usb_init(&app->usb, options, !app->bench);
#if PS_TIER_ID >= 3
    ps_app_spools_init(&app->spools, options, !app->bench);
#endif
#if PS_TIER_ID >= 3
    ps_app_updates_init(&app->updates, options, !app->bench);
#endif
    ps_diag_init(&app->diag);
    app->next_diag_ms = 0;
    ps_ui_set_layout_path(options->layout_path);
    ps_ui_init();
    ps_ui_set_panel_diagonal(app->fb.reported_diagonal_tenths);
    ps_ui_set_theme_observer(theme_changed, app);
    ps_ui_set_setting_observer(setting_changed, app);
    ps_ui_set_action_observer(action_requested, app);
    ps_ui_set_cfg_preview_provider(cfg_preview_cb, app);
    ps_ui_set_cfg_reset_provider(cfg_reset_cb, app);
    ps_ui_set_cfg_io(cfg_get_cb, cfg_set_cb, app);
    ps_ui_build(lv_screen_active(), &app->model);
    if (!app->bench && ps_policy_allow_wizard() &&
        !ps_setting_get_bool(&app->options.settings, PS_SET_FIRST_RUN_COMPLETE)) {
        (void)ps_wizard_open();
    }
    lv_refr_now(app->display);
    ps_app_display_power(app);
    app->started_ms = ps_now_ms();
    app->last_touch_ms = app->started_ms;
    if (app->bench) {
        app->deadline_ms = app->started_ms + (int64_t)options->bench_seconds * 1000;
    }
    result = ps_app_loop(app);
    if (app->bench) {
        ps_app_bench_report(options->bench_seconds, app->fb.width, app->fb.height, app->flushes,
                            ps_now_ms() - app->started_ms);
    }

cleanup:
    if (app->config_dirty && !app->bench && app->options.config_path[0] != '\0') {
        if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
            app->config_dirty = false;
        }
    }
    ps_app_files_close(&app->files);
    ps_app_usb_close(&app->usb);
#if PS_TIER_ID >= 3
    ps_app_spools_close(&app->spools);
#endif
#if PS_TIER_ID >= 3
    ps_app_updates_close(&app->updates);
#endif
    ps_http_async_abort(&app->console_job);
    ps_http_async_abort(&app->kinematics_job);
    ps_http_async_abort(&app->calibration_job);
    if (app->session_ready) {
        ps_session_shutdown(&app->session);
    }
    if (lv_ready) {
        lv_deinit();
    }
    ps_app_display_free(app);
    ps_evdev_close(&app->touch);
    ps_backlight_close(&app->backlight);
    ps_fbdev_close(&app->fb);
    close_pipe(app);
    return result;
}
