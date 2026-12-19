/*
 * Purpose: Shares JSON access and merge contracts between session merge modules.
 * Ownership: Mutates only the supplied session, snapshot or calibration.
 * Threading: Single session owner thread.
 * Lifetime: JSON values are borrowed for the current merge only.
 * Related: net/ps_session_merge.c, net/ps_session_calibration.c.
 */
#ifndef PS_SESSION_MERGE_INTERNAL_H
#define PS_SESSION_MERGE_INTERNAL_H

#include "net/ps_session_internal.h"
#include "net/ps_session_merge.h"
#include <string.h>

ps_calibration *ps_session_calibration_prepare(ps_session *session);
void ps_session_calibration_commit(ps_session *session);
void ps_session_merge_configfile(yyjson_val *status, ps_calibration *cal);
void ps_session_merge_heaters(yyjson_val *status, ps_snapshot *snapshot);
void ps_session_merge_extruder_telemetry(yyjson_val *status, ps_snapshot *snapshot);
void ps_session_merge_toolhead_telemetry(yyjson_val *toolhead, ps_snapshot *snapshot);
void ps_session_merge_bed_mesh(yyjson_val *status, ps_snapshot *snapshot);
void ps_session_merge_gcode_extras(yyjson_val *gcode, ps_snapshot *snapshot);
void ps_session_merge_sensors(yyjson_val *status, ps_snapshot *snapshot);
void ps_session_merge_fan(yyjson_val *status, ps_snapshot *snapshot);
void ps_session_merge_light(yyjson_val *status, ps_snapshot *snapshot);
void ps_session_merge_print_extras(yyjson_val *print_stats, ps_snapshot *snapshot);
void ps_session_merge_excluded(yyjson_val *status, ps_snapshot *snapshot);

static inline yyjson_val *object_at(yyjson_val *parent, const char *key) {
    yyjson_val *value = parent == NULL ? NULL : yyjson_obj_get(parent, key);
    return yyjson_is_obj(value) ? value : NULL;
}

static inline double number_at(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    return yyjson_is_num(value) ? yyjson_get_num(value) : fallback;
}

static inline bool number_present(yyjson_val *object, const char *key, double *out) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    if (out == NULL || !yyjson_is_num(value)) {
        return false;
    }
    *out = yyjson_get_num(value);
    return true;
}

static inline bool string_at(yyjson_val *object, const char *key, char *out, size_t capacity) {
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

static inline yyjson_val *first_prefixed(yyjson_val *parent, const char *prefix) {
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

#endif /* PS_SESSION_MERGE_INTERNAL_H */
