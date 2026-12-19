/*
 * Purpose: Merges Print details, filament totals and object exclusions.
 * Ownership: Mutates only the supplied snapshot.
 * Threading: Single session owner thread.
 * Lifetime: Retains no JSON pointers.
 * Related: net/ps_session_merge.c, net/ps_session_merge_internal.h.
 */
#include "net/ps_session_merge_internal.h"

#include <math.h>

static uint16_t clamp_layer(double value) {
    if (!isfinite(value) || value <= 0.0) {
        return 0;
    }
    return value > 65535.0 ? 65535u : (uint16_t)value;
}

void ps_session_merge_print_extras(yyjson_val *print_stats, ps_snapshot *snapshot) {
    yyjson_val *info = object_at(print_stats, "info");
    double current_layer = number_at(info, "current_layer", NAN);
    double total_layer = number_at(info, "total_layer", NAN);
    double used = number_at(print_stats, "filament_used", NAN);
    if (isfinite(total_layer) && total_layer > 0.0) {
        snapshot->layers_present = true;
        snapshot->total_layers = clamp_layer(total_layer);
        snapshot->layer = clamp_layer(current_layer);
    }
    if (isfinite(used) && used >= 0.0) {
        snapshot->filament_used_valid = true;
        snapshot->filament_used_mm = used > 1.0e9 ? 1.0e9f : (float)used;
    }
}

static bool copy_object_name(const char *name, char *out) {
    size_t length;
    size_t index;
    if (name == NULL || name[0] == '\0') {
        return false;
    }
    length = strlen(name);
    if (length >= PS_NAME_MAX) {
        length = PS_NAME_MAX - 1;
    }
    for (index = 0; index < length; index++) {
        unsigned char character = (unsigned char)name[index];
        if (character < 0x20u || character == 0x7fu) {
            return false;
        }
    }
    memcpy(out, name, length);
    out[length] = '\0';
    return true;
}

static void merge_active_objects(yyjson_val *exclude, ps_snapshot *snapshot) {
    yyjson_val *list = exclude == NULL ? NULL : yyjson_obj_get(exclude, "objects");
    size_t index;
    snapshot->object_count = 0;
    if (!yyjson_is_arr(list)) {
        return;
    }
    for (index = 0;
         index < yyjson_arr_size(list) && snapshot->object_count < PS_SNAPSHOT_OBJECTS_MAX;
         index++) {
        yyjson_val *item = yyjson_arr_get(list, index);
        if (!yyjson_is_str(item)) {
            continue;
        }
        if (copy_object_name(yyjson_get_str(item), snapshot->objects[snapshot->object_count])) {
            snapshot->object_count++;
        }
    }
}

void ps_session_merge_excluded(yyjson_val *status, ps_snapshot *snapshot) {
    yyjson_val *exclude = object_at(status, "exclude_object");
    yyjson_val *list = exclude == NULL ? NULL : yyjson_obj_get(exclude, "excluded_objects");
    size_t index;
    snapshot->excluded_count = 0;
    snapshot->object_count = 0;
    merge_active_objects(exclude, snapshot);
    if (!yyjson_is_arr(list)) {
        return;
    }
    for (index = 0; index < yyjson_arr_size(list) && snapshot->excluded_count < PS_MAX_EXCLUDED;
         index++) {
        yyjson_val *item = yyjson_arr_get(list, index);
        const char *name;
        size_t length;
        if (!yyjson_is_str(item)) {
            continue;
        }
        name = yyjson_get_str(item);
        length = strlen(name);
        if (length >= PS_NAME_MAX) {
            length = PS_NAME_MAX - 1;
        }
        memcpy(snapshot->excluded[snapshot->excluded_count], name, length);
        snapshot->excluded[snapshot->excluded_count][length] = '\0';
        snapshot->excluded_count++;
    }
}
