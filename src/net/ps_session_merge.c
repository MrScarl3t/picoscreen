/*
 * Purpose: Merges partial Moonraker status objects into a bounded ps_snapshot.
 * Ownership: Mutates only the caller's ps_session snapshot and status fields.
 * Threading: Called from the single session owner thread.
 * Lifetime: Copies values immediately; retains no yyjson pointers.
 * Related: net/ps_session_parse.c, net/ps_session_internal.h.
 */
#include "net/ps_session_merge_internal.h"

#include <math.h>
#include <stdio.h>

#include "net/ps_moonraker.h"

static uint32_t seconds_or_zero(double value) {
    if (!isfinite(value) || value <= 0.0) {
        return 0;
    }
    return value > 4294967295.0 ? 4294967295u : (uint32_t)value;
}

static void merge_status_object(ps_session *session, yyjson_val *status) {
    ps_snapshot *snapshot = &session->snapshot;
    ps_calibration *cal = &session->calibration;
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
    bool timing_updated = false;
    ps_session_merge_configfile(status, cal);
    ps_session_merge_heaters(status, snapshot);
    ps_session_merge_extruder_telemetry(status, snapshot);
    ps_session_merge_sensors(status, snapshot);
    ps_session_merge_fan(status, snapshot);
    ps_session_merge_bed_mesh(status, snapshot);
    ps_session_merge_excluded(status, snapshot);
    ps_session_merge_light(status, snapshot);
    if (print_stats != NULL) {
        double value;
        if (string_at(print_stats, "state", state, sizeof(state))) {
            snapshot->state = ps_print_state_from_string(state);
        }
        (void)string_at(print_stats, "filename", snapshot->filename, sizeof(snapshot->filename));
        if (number_present(print_stats, "print_duration", &value)) {
            snapshot->print_duration_s = seconds_or_zero(value);
            timing_updated = true;
        }
        message[0] = '\0';
        if (string_at(print_stats, "message", message, sizeof(message))) {
            snprintf(snapshot->message, sizeof(snapshot->message), "%s", message);
        }
        ps_session_merge_print_extras(print_stats, snapshot);
    }
    if (display != NULL) {
        progress = number_at(display, "progress", NAN);
        if (isfinite(progress) && progress >= 0.0 && progress <= 1.0) {
            snapshot->progress = (float)progress;
            timing_updated = true;
        }
        message[0] = '\0';
        if (string_at(display, "message", message, sizeof(message)) && message[0] != '\0') {
            snprintf(snapshot->message, sizeof(snapshot->message), "%s", message);
        }
    }
    if (sdcard != NULL) {
        double value;
        progress = number_at(sdcard, "progress", NAN);
        double displayed = number_at(display, "progress", NAN);
        if (!(isfinite(displayed) && displayed >= 0.0 && displayed <= 1.0) && isfinite(progress) &&
            progress >= 0.0 && progress <= 1.0) {
            snapshot->progress = (float)progress;
            timing_updated = true;
        }
        if (number_present(sdcard, "file_position", &value)) {
            snapshot->file_position = seconds_or_zero(value);
        }
    }
    if (timing_updated) {
        if (snapshot->progress > 0.0f && snapshot->progress <= 1.0f &&
            snapshot->print_duration_s > 0) {
            snapshot->estimated_total_s =
                seconds_or_zero((double)snapshot->print_duration_s / snapshot->progress);
        } else {
            snapshot->estimated_total_s = 0;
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
        ps_session_merge_gcode_extras(gcode, snapshot);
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
        ps_session_merge_toolhead_telemetry(toolhead, snapshot);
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
    if (session == NULL || !yyjson_is_obj(status) || yyjson_obj_size(status) == 0) {
        return;
    }
    merge_status_object(session, status);
    session->snapshot.updated_monotonic_ms = now;
    session->status.sequence = session->snapshot.sequence;
    session->status.last_status_monotonic_ms = now;
    session->status.stale = false;
}
