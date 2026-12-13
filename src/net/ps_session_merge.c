/*
 * Purpose: Merges partial Moonraker status objects into a bounded ps_snapshot.
 * Ownership: Mutates only the caller's ps_session snapshot and status fields.
 * Threading: Called from the single session owner thread.
 * Lifetime: Copies values immediately; retains no yyjson pointers.
 * Related: net/ps_session_parse.c, net/ps_session_internal.h.
 */
#include "net/ps_session_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "net/ps_moonraker.h"

static yyjson_val *object_at(yyjson_val *parent, const char *key) {
    yyjson_val *value = parent == NULL ? NULL : yyjson_obj_get(parent, key);
    return yyjson_is_obj(value) ? value : NULL;
}

static double number_at(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    return yyjson_is_num(value) ? yyjson_get_num(value) : fallback;
}

static bool number_present(yyjson_val *object, const char *key, double *out) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    if (out == NULL || !yyjson_is_num(value)) {
        return false;
    }
    *out = yyjson_get_num(value);
    return true;
}

static bool string_at(yyjson_val *object, const char *key, char *out, size_t capacity) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    const char *text;
    size_t length;
    if (out == NULL || capacity == 0) {
        return false;
    }
    if (yyjson_is_null(value)) {
        out[0] = '\0';
        return true;
    }
    if (!yyjson_is_str(value)) {
        return false;
    }
    text = yyjson_get_str(value);
    length = strlen(text);
    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(out, text, length);
    out[length] = '\0';
    return true;
}

static yyjson_val *first_prefixed(yyjson_val *parent, const char *prefix) {
    size_t prefix_length = strlen(prefix);
    yyjson_obj_iter iterator;
    yyjson_val *key;
    if (!yyjson_is_obj(parent)) {
        return NULL;
    }
    iterator = yyjson_obj_iter_with(parent);
    while ((key = yyjson_obj_iter_next(&iterator)) != NULL) {
        const char *name = yyjson_get_str(key);
        if (name != NULL && strncmp(name, prefix, prefix_length) == 0) {
            return yyjson_obj_iter_get_val(key);
        }
    }
    return NULL;
}

static yyjson_val *chamber_object(yyjson_val *status) {
    static const char *const NAMES[] = {"chamber", "heater_chamber", "temperature_sensor chamber"};
    size_t index;
    for (index = 0; index < sizeof(NAMES) / sizeof(NAMES[0]); index++) {
        yyjson_val *value = object_at(status, NAMES[index]);
        if (value != NULL) {
            return value;
        }
    }
    return NULL;
}

static void merge_heater(yyjson_val *object, ps_heater_state *heater) {
    double current;
    double target;
    if (object == NULL) {
        return;
    }
    current = number_at(object, "temperature", NAN);
    target = number_at(object, "target", NAN);
    if (isfinite(current) && current >= -100.0 && current <= 500.0) {
        heater->present = true;
        heater->current_c = (float)current;
    }
    if (isfinite(target) && target >= 0.0 && target <= 500.0) {
        heater->present = true;
        heater->target_c = (float)target;
    }
}

static uint32_t seconds_or_zero(double value) {
    if (!isfinite(value) || value <= 0.0) {
        return 0;
    }
    return value > 4294967295.0 ? 4294967295u : (uint32_t)value;
}

static void merge_status_object(ps_session *session, yyjson_val *status) {
    ps_snapshot *snapshot = &session->snapshot;
    yyjson_val *print_stats = object_at(status, "print_stats");
    yyjson_val *display = object_at(status, "display_status");
    yyjson_val *sdcard = object_at(status, "virtual_sdcard");
    yyjson_val *gcode = object_at(status, "gcode_move");
    yyjson_val *toolhead = object_at(status, "toolhead");
    yyjson_val *webhooks = object_at(status, "webhooks");
    yyjson_val *mcu = object_at(status, "mcu");
    char message[PS_MESSAGE_MAX];
    char state[32];
    double progress;
    merge_heater(first_prefixed(status, "extruder"), &snapshot->hotend);
    merge_heater(object_at(status, "heater_bed"), &snapshot->bed);
    merge_heater(chamber_object(status), &snapshot->chamber);
    if (print_stats != NULL) {
        double value;
        if (string_at(print_stats, "state", state, sizeof(state))) {
            snapshot->state = ps_print_state_from_string(state);
        }
        (void)string_at(print_stats, "filename", snapshot->filename, sizeof(snapshot->filename));
        if (number_present(print_stats, "print_duration", &value)) {
            snapshot->print_duration_s = seconds_or_zero(value);
        }
        if (number_present(print_stats, "total_duration", &value)) {
            snapshot->estimated_total_s = seconds_or_zero(value);
        }
        message[0] = '\0';
        if (string_at(print_stats, "message", message, sizeof(message))) {
            snprintf(snapshot->message, sizeof(snapshot->message), "%s", message);
        }
    }
    if (display != NULL) {
        progress = number_at(display, "progress", NAN);
        if (isfinite(progress) && progress >= 0.0 && progress <= 1.0) {
            snapshot->progress = (float)progress;
        }
        message[0] = '\0';
        if (string_at(display, "message", message, sizeof(message))) {
            snprintf(snapshot->message, sizeof(snapshot->message), "%s", message);
        }
    }
    if (sdcard != NULL) {
        double value;
        progress = number_at(sdcard, "progress", NAN);
        if (isfinite(progress) && progress >= 0.0 && progress <= 1.0) {
            snapshot->progress = (float)progress;
        }
        if (number_present(sdcard, "file_position", &value)) {
            snapshot->file_position = seconds_or_zero(value);
        }
    }
    if (gcode != NULL) {
        double speed = number_at(gcode, "speed_factor", NAN);
        double flow = number_at(gcode, "flow_factor", NAN);
        if (isfinite(speed) && speed >= 0.0 && speed <= 10.0) {
            snapshot->speed_factor = (float)speed;
        }
        if (isfinite(flow) && flow >= 0.0 && flow <= 10.0) {
            snapshot->flow_factor = (float)flow;
        }
    }
    if (toolhead != NULL) {
        char homed[16];
        if (string_at(toolhead, "homed_axes", homed, sizeof(homed))) {
            uint8_t axes = 0;
            const char *cursor;
            for (cursor = homed; *cursor != '\0'; cursor++) {
                if (*cursor == 'x') {
                    axes |= 0x01u;
                } else if (*cursor == 'y') {
                    axes |= 0x02u;
                } else if (*cursor == 'z') {
                    axes |= 0x04u;
                }
            }
            snapshot->homed_axes = axes;
        }
    }
    if (webhooks != NULL) {
        if (string_at(webhooks, "state", state, sizeof(state))) {
            session->status.klippy_ready = strcmp(state, "ready") == 0;
        }
    }
    if (mcu != NULL) {
        if (string_at(mcu, "app", session->server.mcu_app, sizeof(session->server.mcu_app))) {
            ps_server_info_refresh(&session->server);
        }
    }
    snapshot->sequence++;
}

void ps_session_merge_status(ps_session *session, yyjson_val *status, int64_t now) {
    if (session == NULL || !yyjson_is_obj(status)) {
        return;
    }
    merge_status_object(session, status);
    session->snapshot.updated_monotonic_ms = now;
    session->status.sequence = session->snapshot.sequence;
    session->status.last_status_monotonic_ms = now;
    session->status.stale = false;
}
