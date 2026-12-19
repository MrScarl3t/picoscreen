/*
 * Purpose: Maps session link state and snapshots onto the UI model.
 * Ownership: Mutates only the caller's model and change-tracking values.
 * Threading: Single-threaded; no I/O of its own.
 * Lifetime: No allocation; all values are copied.
 * Related: app/ps_app_sync.h, net/ps_session.c.
 */
#include "app/ps_app_sync.h"

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "core/ps_time.h"
#include "core/ps_types.h"

static bool contains_ci(const char *text, const char *needle) {
    size_t needle_length;
    size_t index;
    if (text == NULL || needle == NULL) {
        return false;
    }
    needle_length = strlen(needle);
    if (needle_length == 0) {
        return false;
    }
    for (; *text != '\0'; text++) {
        for (index = 0; index < needle_length; index++) {
            if (text[index] == '\0' ||
                tolower((unsigned char)text[index]) != tolower((unsigned char)needle[index])) {
                break;
            }
        }
        if (index == needle_length) {
            return true;
        }
    }
    return false;
}

static int32_t link_state(const ps_session *session, int64_t now) {
    const ps_session_status *status = ps_session_status_get(session);
    if (status == NULL) {
        return PS_LINK_DISCONNECTED;
    }
    if (status->state == PS_SESSION_LIVE) {
        return ps_session_is_stale(session, now) ? PS_LINK_STALE : PS_LINK_LIVE;
    }
    if (status->state == PS_SESSION_CONNECTING || status->state == PS_SESSION_DISCOVERING ||
        status->state == PS_SESSION_SUBSCRIBING) {
        return PS_LINK_CONNECTING;
    }
    return PS_LINK_DISCONNECTED;
}

bool ps_app_model_sync(ps_ui_model *model, ps_session *session, int64_t now, uint64_t *sequence,
                       int32_t *link_seen, bool *stale_seen) {
    const ps_snapshot *snapshot;
    int32_t link;
    bool stale;
    bool console_changed;
    bool klippy_shutdown_now;
    bool klippy_changed;
    if (model == NULL || session == NULL || sequence == NULL || link_seen == NULL ||
        stale_seen == NULL) {
        return false;
    }
    ps_session_step(session, now);
    snapshot = ps_session_snapshot_get(session);
    if (snapshot == NULL) {
        return false;
    }
    link = link_state(session, now);
    stale = link == PS_LINK_STALE;
    console_changed = session->console_seq != model->console_seq;
    if (session->server.klippy_state[0] != '\0') {
        klippy_shutdown_now = contains_ci(session->server.klippy_state, "shutdown");
        klippy_changed = strcmp(model->klippy_state, session->server.klippy_state) != 0 ||
                         model->klippy_shutdown != klippy_shutdown_now;
    } else {
        klippy_shutdown_now = model->klippy_shutdown;
        klippy_changed = false;
    }
    {
        bool meta_changed = model->generation != session->generation ||
                            model->control_enabled != session->control_enabled;
        if (snapshot->sequence == *sequence && link == *link_seen && stale == *stale_seen &&
            !meta_changed && !console_changed && !klippy_changed) {
            return false;
        }
    }
    if (snapshot->sequence != *sequence) {
        char klippy_state[PS_VERSION_MAX];
        bool klippy_shutdown = model->klippy_shutdown;
        m3e_mode_t theme = model->theme;
        uint32_t seed = model->seed;
        int32_t rotation = model->rotation;
        int32_t screen_diagonal = model->screen_diagonal_tenths;
        int32_t backlight = model->backlight;
        int32_t auto_sleep = model->auto_sleep;
        int32_t motion_level = model->motion_level;
        int32_t font = model->font;
        int32_t motion_speed = model->motion_speed;
        bool sleep_during_print = model->sleep_during_print;
        int32_t ambient_mode = model->ambient_mode;
        int32_t ambient_brightness = model->ambient_brightness;
        int32_t ambient_content = model->ambient_content;
        bool ambient_pixel_shift = model->ambient_pixel_shift;
        int32_t estop_mode = model->estop_mode;
        int32_t touch_lock_hold_ms = model->touch_lock_hold_ms;
        int32_t fault_attention = model->fault_attention;
        int32_t log_level = model->log_level;
        int32_t language = model->language;
        bool auto_reconnect = model->auto_reconnect;
        bool first_run_complete = model->first_run_complete;
        bool dev_mode = model->dev_mode;
        int32_t profile = model->profile;
        bool show_graph = model->show_graph;
        int32_t overview_mode = model->overview_mode;
        int32_t graph_history_pts = model->graph_history_pts;
        bool thumbnails = model->thumbnails;
        uint8_t file_layout = model->file_layout;
        bool animations = model->animations;
        int32_t poll_rate_hz = model->poll_rate_hz;
        bool changed_only = model->changed_only;
        int32_t console_limit = model->console_limit;
        bool debug_overlay = model->debug_overlay;
        bool touch_targets = model->touch_targets;
        int32_t network_timeout = model->network_timeout;
        int32_t maint_carbon_h = model->maint_carbon_h;
        int32_t maint_nozzle_h = model->maint_nozzle_h;
        int32_t maint_lube_h = model->maint_lube_h;
        int32_t screen = model->active_screen;
        int32_t active_sheet = model->active_sheet;
        int32_t sheet_offsets_milli[4];
        ps_calibration cal = model->cal;
        int32_t mpc_fan_breakpoints = model->mpc_fan_breakpoints;
        bool mpc_ambient_sensor = model->mpc_ambient_sensor;
        memcpy(sheet_offsets_milli, model->sheet_offsets_milli, sizeof(sheet_offsets_milli));
#if PS_TIER_ID >= 3
        ps_spools spools = model->spools;
#endif
#if PS_TIER_ID >= 3
        ps_update_status updates = model->updates;
        ps_power_devices power = model->power;
#endif
        ps_diag diag = model->diag;
        snprintf(klippy_state, sizeof(klippy_state), "%s", model->klippy_state);
        {
            /* USB and self-update state are owned by their app controllers. */
            size_t usb_start = offsetof(ps_ui_model, usb_present);
            size_t usb_end = offsetof(ps_ui_model, queue);
            size_t clear_end = sizeof(*model);
#if PS_TIER_ID >= 3
            clear_end = offsetof(ps_ui_model, self_update_status);
            size_t update_end = offsetof(ps_ui_model, diag);
            memset((unsigned char *)model + update_end, 0, sizeof(*model) - update_end);
#endif
            memset(model, 0, usb_start);
            memset((unsigned char *)model + usb_end, 0, clear_end - usb_end);
        }
        model->theme = theme;
        model->seed = seed;
        model->rotation = rotation;
        model->screen_diagonal_tenths = screen_diagonal;
        model->backlight = backlight;
        model->auto_sleep = auto_sleep;
        model->motion_level = motion_level;
        model->font = font;
        model->motion_speed = motion_speed;
        model->sleep_during_print = sleep_during_print;
        model->ambient_mode = ambient_mode;
        model->ambient_brightness = ambient_brightness;
        model->ambient_content = ambient_content;
        model->ambient_pixel_shift = ambient_pixel_shift;
        model->estop_mode = estop_mode;
        model->touch_lock_hold_ms = touch_lock_hold_ms;
        model->fault_attention = fault_attention;
        model->log_level = log_level;
        model->language = language;
        model->auto_reconnect = auto_reconnect;
        model->first_run_complete = first_run_complete;
        model->dev_mode = dev_mode;
        model->profile = profile;
        model->show_graph = show_graph;
        model->overview_mode = overview_mode;
        model->graph_history_pts = graph_history_pts;
        model->thumbnails = thumbnails;
        model->file_layout = file_layout;
        model->animations = animations;
        model->poll_rate_hz = poll_rate_hz;
        model->changed_only = changed_only;
        model->console_limit = console_limit;
        model->debug_overlay = debug_overlay;
        model->touch_targets = touch_targets;
        model->network_timeout = network_timeout;
        model->maint_carbon_h = maint_carbon_h;
        model->maint_nozzle_h = maint_nozzle_h;
        model->maint_lube_h = maint_lube_h;
        model->active_screen = screen;
        model->active_sheet = active_sheet;
        memcpy(model->sheet_offsets_milli, sheet_offsets_milli, sizeof(sheet_offsets_milli));
        model->cal = cal;
        {
            const ps_calibration *live = ps_session_calibration_get(session);
            if (live != NULL && live->seen) {
                model->cal = *live;
            }
        }
        model->mpc_fan_breakpoints = mpc_fan_breakpoints;
        model->mpc_ambient_sensor = mpc_ambient_sensor;
#if PS_TIER_ID >= 3
        model->spools = spools;
#endif
#if PS_TIER_ID >= 3
        model->updates = updates;
        model->power = power;
#endif
        model->diag = diag;
        snprintf(model->klippy_state, sizeof(model->klippy_state), "%s", klippy_state);
        model->klippy_shutdown = klippy_shutdown;
        model->snap = *snapshot;
        model->caps = session->capabilities;
        model->firmware = session->server.firmware;
        model->eta_s = snapshot->estimated_total_s > snapshot->print_duration_s
                           ? snapshot->estimated_total_s - snapshot->print_duration_s
                           : 0;
        model->z_offset_valid = snapshot->z_offset_present;
        model->z_offset = snapshot->z_offset_present ? snapshot->z_offset_mm : 0.0f;
        model->layer = snapshot->layers_present ? snapshot->layer : 0;
        model->layers = snapshot->layers_present ? snapshot->total_layers : 0;
        model->layers_valid = snapshot->layers_present;
        model->mcu_temp_valid = snapshot->mcu_temp.present;
        model->mcu_temp_c = snapshot->mcu_temp.present ? snapshot->mcu_temp.current_c : 0.0f;
        model->host_temp_valid = snapshot->host_temp.present;
        model->host_temp_c = snapshot->host_temp.present ? snapshot->host_temp.current_c : 0.0f;
        model->fan_count = snapshot->fan.present ? 1 : 0;
        model->fans_valid = snapshot->fan.present;
        if (snapshot->fan.present) {
            float percent = snapshot->fan.percent;
            if (percent < 0.0f)
                percent = 0.0f;
            if (percent > 100.0f)
                percent = 100.0f;
            model->fans[0] = (uint8_t)(percent + 0.5f);
        }
        model->light_valid = snapshot->light_present;
        model->light_on = snapshot->light_present && snapshot->light_on;
        model->excluded_count = snapshot->excluded_count;
        if (model->excluded_count > PS_UI_EXCLUDED_MAX)
            model->excluded_count = PS_UI_EXCLUDED_MAX;
        for (uint8_t index = 0; index < model->excluded_count; index++) {
            snprintf(model->excluded[index], sizeof(model->excluded[index]), "%s",
                     snapshot->excluded[index]);
        }
        model->object_count = snapshot->object_count;
        if (model->object_count > PS_UI_OBJECTS_MAX)
            model->object_count = PS_UI_OBJECTS_MAX;
        for (uint8_t index = 0; index < model->object_count; index++) {
            snprintf(model->objects[index], sizeof(model->objects[index]), "%s",
                     snapshot->objects[index]);
        }
    }
    if (console_changed || snapshot->sequence != *sequence) {
        uint32_t count = session->console_count;
        uint32_t start;
        if (count > PS_UI_CONSOLE_LINES) {
            count = PS_UI_CONSOLE_LINES;
        }
        start =
            (session->console_head + PS_SESSION_CONSOLE_LINES - count) % PS_SESSION_CONSOLE_LINES;
        for (uint32_t index = 0; index < count; index++) {
            snprintf(model->console[index], sizeof(model->console[index]), "%s",
                     session->console[start]);
            start = (start + 1u) % PS_SESSION_CONSOLE_LINES;
        }
        model->console_count = (uint8_t)count;
        model->console_seq = session->console_seq;
    }
    model->generation = session->generation;
    snprintf(model->kinematics, sizeof(model->kinematics), "%s", session->kinematics);
    model->control_enabled = session->control_enabled;
    if (session->server.klippy_state[0] != '\0') {
        snprintf(model->klippy_state, sizeof(model->klippy_state), "%s",
                 session->server.klippy_state);
        model->klippy_shutdown = klippy_shutdown_now;
    }
    model->link_state = link;
    model->link_stale = stale;
    *sequence = snapshot->sequence;
    *link_seen = link;
    *stale_seen = stale;
    return true;
}
