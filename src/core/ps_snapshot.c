#include "core/ps_snapshot.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static bool bounded_string(const char *text, size_t cap) {
    return memchr(text, '\0', cap) != NULL;
}

static bool bounded_names(const char names[][PS_NAME_MAX], uint8_t count, uint8_t limit) {
    uint8_t index;
    if (count > limit) {
        return false;
    }
    for (index = 0; index < count; index++) {
        if (!bounded_string(names[index], PS_NAME_MAX)) {
            return false;
        }
    }
    return true;
}

static bool temperature_ok(const ps_heater_state *heater) {
    if (!heater->present) {
        return true;
    }
    if (!isfinite(heater->current_c) || !isfinite(heater->target_c)) {
        return false;
    }
    return heater->current_c >= -100.0f && heater->current_c <= 500.0f &&
           heater->target_c >= 0.0f && heater->target_c <= 500.0f;
}

void ps_snapshot_init(ps_snapshot *snapshot) {
    if (snapshot != NULL) {
        memset(snapshot, 0, sizeof(*snapshot));
    }
}

void ps_snapshot_touch(ps_snapshot *snapshot, int64_t now_monotonic_ms) {
    if (snapshot != NULL) {
        snapshot->updated_monotonic_ms = now_monotonic_ms;
        snapshot->sequence++;
    }
}

bool ps_snapshot_is_fresh(const ps_snapshot *snapshot, int64_t now_monotonic_ms) {
    int64_t age;
    if (snapshot == NULL || snapshot->updated_monotonic_ms <= 0 ||
        now_monotonic_ms < snapshot->updated_monotonic_ms) {
        return false;
    }
    age = now_monotonic_ms - snapshot->updated_monotonic_ms;
    return age <= (int64_t)PS_SNAPSHOT_FRESH_MS;
}

bool ps_snapshot_validate(const ps_snapshot *snapshot, char *why, size_t why_cap) {
    const char *reason = NULL;
    if (snapshot == NULL) {
        reason = "snapshot is null";
    } else if (!bounded_string(snapshot->printer.host, sizeof(snapshot->printer.host))) {
        reason = "printer host is not terminated";
    } else if (!bounded_string(snapshot->printer.name, sizeof(snapshot->printer.name))) {
        reason = "printer name is not terminated";
    } else if (!bounded_string(snapshot->filename, sizeof(snapshot->filename))) {
        reason = "filename is not terminated";
    } else if (!bounded_string(snapshot->message, sizeof(snapshot->message))) {
        reason = "message is not terminated";
    } else if (!bounded_string(snapshot->mesh_profile, sizeof(snapshot->mesh_profile))) {
        reason = "mesh profile is not terminated";
    } else if (!bounded_names(snapshot->excluded, snapshot->excluded_count, PS_MAX_EXCLUDED)) {
        reason = "excluded object list is invalid";
    } else if (!bounded_names(snapshot->objects, snapshot->object_count, PS_SNAPSHOT_OBJECTS_MAX)) {
        reason = "object list is invalid";
    } else if (!temperature_ok(&snapshot->hotend) || !temperature_ok(&snapshot->bed) ||
               !temperature_ok(&snapshot->chamber)) {
        reason = "heater value is out of range";
    } else if (snapshot->mesh_valid &&
               (snapshot->mesh_rows < 1 || snapshot->mesh_rows > PS_MESH_MAX ||
                snapshot->mesh_cols < 1 || snapshot->mesh_cols > PS_MESH_MAX)) {
        reason = "bed mesh dimensions are out of range";
    } else if (!isfinite(snapshot->progress) || snapshot->progress < 0.0f ||
               snapshot->progress > 1.0f) {
        reason = "progress is out of range";
    } else if (!isfinite(snapshot->speed_factor) || snapshot->speed_factor < 0.0f ||
               snapshot->speed_factor > 10.0f) {
        reason = "speed factor is out of range";
    } else if (!isfinite(snapshot->flow_factor) || snapshot->flow_factor < 0.0f ||
               snapshot->flow_factor > 10.0f) {
        reason = "flow factor is out of range";
    } else if (snapshot->state < PS_PRINT_UNKNOWN || snapshot->state > PS_PRINT_CANCELLED) {
        reason = "print state is invalid";
    }
    if (reason == NULL && snapshot != NULL && snapshot->mesh_valid) {
        for (uint8_t row = 0; row < snapshot->mesh_rows && reason == NULL; row++) {
            for (uint8_t col = 0; col < snapshot->mesh_cols; col++) {
                float value = snapshot->mesh[row][col];
                if (!isfinite(value) || value < -50.0f || value > 50.0f) {
                    reason = "bed mesh value is out of range";
                    break;
                }
            }
        }
    }
    if (reason != NULL && why != NULL && why_cap > 0) {
        snprintf(why, why_cap, "%s", reason);
    }
    return reason == NULL;
}
