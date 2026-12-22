/*
 * Purpose: Maps session link state and snapshots onto the UI model.
 * Ownership: Mutates only the caller's model and change-tracking values.
 * Threading: Single-threaded; no I/O of its own.
 * Lifetime: No allocation; all values are copied.
 * Related: app/ps_app_sync.h, net/ps_session.c.
 */
#include "app/ps_app_sync.h"

#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "core/ps_str.h"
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
        const ps_calibration *live = ps_session_calibration_get(session);
        if (live != NULL && live->seen) {
            model->cal = *live;
        }
        memset(model->fans, 0, sizeof(model->fans));
        memset(model->excluded, 0, sizeof(model->excluded));
        memset(model->objects, 0, sizeof(model->objects));
        model->snap = *snapshot;
        model->caps = session->capabilities;
        model->firmware = session->server.firmware;
        memcpy(model->moonraker_version, session->server.moonraker_version,
               sizeof(model->moonraker_version));
        memcpy(model->klipper_version, session->server.klippy_version,
               sizeof(model->klipper_version));
        if (model->klipper_version[0] == '\0')
            memcpy(model->klipper_version, session->server.software_version,
                   sizeof(model->klipper_version));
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
            if (!isfinite(percent) || percent < 0.0f)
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
            ps_copy_text(model->excluded[index], sizeof(model->excluded[index]),
                         snapshot->excluded[index]);
        }
        model->object_count = snapshot->object_count;
        if (model->object_count > PS_UI_OBJECTS_MAX)
            model->object_count = PS_UI_OBJECTS_MAX;
        for (uint8_t index = 0; index < model->object_count; index++) {
            ps_copy_text(model->objects[index], sizeof(model->objects[index]),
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
            ps_copy_text(model->console[index], sizeof(model->console[index]),
                         session->console[start]);
            start = (start + 1u) % PS_SESSION_CONSOLE_LINES;
        }
        model->console_count = (uint8_t)count;
        model->console_seq = session->console_seq;
    }
    model->generation = session->generation;
    ps_copy_text(model->kinematics, sizeof(model->kinematics), session->kinematics);
    model->control_enabled = session->control_enabled;
    if (session->server.klippy_state[0] != '\0') {
        ps_copy_text(model->klippy_state, sizeof(model->klippy_state),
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
