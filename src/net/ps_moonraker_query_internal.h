/*
 * Purpose: Shares query JSON readers and snapshot telemetry merge contracts.
 * Ownership: Mutates only the supplied snapshot or output buffer.
 * Threading: Single caller thread.
 * Lifetime: JSON values are borrowed for the current parse only.
 * Related: net/ps_moonraker_query.c, net/ps_moonraker_query_telemetry.c.
 */
#ifndef PS_MOONRAKER_QUERY_INTERNAL_H
#define PS_MOONRAKER_QUERY_INTERNAL_H

#include "core/ps_snapshot.h"
#include "net/ps_json.h"
#include <string.h>

void ps_moonraker_query_read_thermal(yyjson_val *status, ps_snapshot *snapshot);
void ps_moonraker_query_read_motion(yyjson_val *status, ps_snapshot *snapshot);

static inline yyjson_val *object_at(yyjson_val *parent, const char *key) {
    yyjson_val *value = yyjson_obj_get(parent, key);
    return yyjson_is_obj(value) ? value : NULL;
}

static inline double number_at(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    if (!yyjson_is_num(value)) {
        return fallback;
    }
    return yyjson_get_num(value);
}

static inline bool string_at(yyjson_val *object, const char *key, char *out, size_t capacity) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    const char *text;
    size_t length;
    if (out == NULL || capacity == 0) {
        return false;
    }
    out[0] = '\0';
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

#endif /* PS_MOONRAKER_QUERY_INTERNAL_H */
