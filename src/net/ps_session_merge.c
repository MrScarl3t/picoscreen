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

static yyjson_val *extruder_object(yyjson_val *status) {
    yyjson_val *value = object_at(status, "extruder");
    if (value != NULL) {
        return value;
    }
    value = first_prefixed(status, "extruder");
    return yyjson_is_obj(value) ? value : NULL;
}

static void merge_extruder_telemetry(yyjson_val *status, ps_snapshot *snapshot) {
    yyjson_val *extruder = extruder_object(status);
    double value;
    if (extruder != NULL && number_present(extruder, "pressure_advance", &value)) {
        if (isfinite(value) && value >= 0.0 && value <= 10.0) {
            snapshot->pressure_advance_valid = true;
            snapshot->pressure_advance = (float)value;
        } else {
            snapshot->pressure_advance_valid = false;
        }
    }
}

static void merge_toolhead_telemetry(yyjson_val *toolhead, ps_snapshot *snapshot) {
    double value;
    if (number_present(toolhead, "max_accel", &value)) {
        if (isfinite(value) && value >= 0.0 && value <= 1.0e6) {
            snapshot->max_accel_valid = true;
            snapshot->max_accel = (float)value;
        } else {
            snapshot->max_accel_valid = false;
        }
    }
    if (number_present(toolhead, "max_velocity", &value)) {
        if (isfinite(value) && value >= 0.0 && value <= 1.0e5) {
            snapshot->max_velocity_valid = true;
            snapshot->max_velocity = (float)value;
        } else {
            snapshot->max_velocity_valid = false;
        }
    }
}

static void merge_bed_mesh(yyjson_val *status, ps_snapshot *snapshot) {
    yyjson_val *bed_mesh = object_at(status, "bed_mesh");
    yyjson_val *matrix;
    size_t rows;
    size_t cols;
    size_t row_index;
    size_t col_index;
    if (bed_mesh == NULL) {
        return;
    }
    snapshot->mesh_valid = false;
    snapshot->mesh_rows = 0;
    snapshot->mesh_cols = 0;
    snapshot->mesh_profile[0] = '\0';
    (void)string_at(bed_mesh, "profile_name", snapshot->mesh_profile,
                    sizeof(snapshot->mesh_profile));
    matrix = yyjson_obj_get(bed_mesh, "probed_matrix");
    if (!yyjson_is_arr(matrix)) {
        return;
    }
    rows = yyjson_arr_size(matrix);
    if (rows < 2 || rows > PS_MESH_MAX) {
        return;
    }
    {
        yyjson_val *first = yyjson_arr_get(matrix, 0);
        if (!yyjson_is_arr(first)) {
            return;
        }
        cols = yyjson_arr_size(first);
        if (cols < 2 || cols > PS_MESH_MAX) {
            return;
        }
    }
    for (row_index = 0; row_index < rows; row_index++) {
        yyjson_val *row = yyjson_arr_get(matrix, row_index);
        if (!yyjson_is_arr(row) || yyjson_arr_size(row) != cols) {
            return;
        }
        for (col_index = 0; col_index < cols; col_index++) {
            yyjson_val *cell = yyjson_arr_get(row, col_index);
            double value;
            if (!yyjson_is_num(cell)) {
                return;
            }
            value = yyjson_get_num(cell);
            if (!isfinite(value) || value < -50.0 || value > 50.0) {
                return;
            }
        }
    }
    for (row_index = 0; row_index < rows; row_index++) {
        yyjson_val *row = yyjson_arr_get(matrix, row_index);
        for (col_index = 0; col_index < cols; col_index++) {
            snapshot->mesh[row_index][col_index] =
                (float)yyjson_get_num(yyjson_arr_get(row, col_index));
        }
    }
    snapshot->mesh_rows = (uint8_t)rows;
    snapshot->mesh_cols = (uint8_t)cols;
    snapshot->mesh_valid = true;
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

static bool name_contains_ci(const char *text, const char *needle) {
    size_t length = strlen(text);
    size_t needle_length = strlen(needle);
    size_t index;
    if (needle_length == 0 || needle_length > length) {
        return false;
    }
    for (index = 0; index + needle_length <= length; index++) {
        size_t offset;
        for (offset = 0; offset < needle_length; offset++) {
            char left = text[index + offset];
            char right = needle[offset];
            if (left >= 'A' && left <= 'Z') {
                left = (char)(left - 'A' + 'a');
            }
            if (right >= 'A' && right <= 'Z') {
                right = (char)(right - 'A' + 'a');
            }
            if (left != right) {
                break;
            }
        }
        if (offset == needle_length) {
            return true;
        }
    }
    return false;
}

static void read_sensor(yyjson_val *object, ps_sensor_state *sensor) {
    double value = number_at(object, "temperature", NAN);
    if (isfinite(value) && value >= -100.0 && value <= 500.0) {
        sensor->present = true;
        sensor->current_c = (float)value;
    }
}

static bool is_temperature_host(const char *name) {
    return strncmp(name, "temperature_host", 16) == 0 && (name[16] == '\0' || name[16] == ' ');
}

static void merge_sensors(yyjson_val *status, ps_snapshot *snapshot) {
    yyjson_obj_iter iterator;
    yyjson_val *key;
    if (!yyjson_is_obj(status)) {
        return;
    }
    iterator = yyjson_obj_iter_with(status);
    while ((key = yyjson_obj_iter_next(&iterator)) != NULL) {
        const char *name = yyjson_get_str(key);
        yyjson_val *object = yyjson_obj_iter_get_val(key);
        if (name == NULL || !yyjson_is_obj(object)) {
            continue;
        }
        if (is_temperature_host(name)) {
            read_sensor(object, &snapshot->host_temp);
        } else if (strcmp(name, "mcu") == 0) {
            /* Some Kalico builds expose a direct MCU temperature; harmless if absent. */
            if (!snapshot->mcu_temp.present) {
                read_sensor(object, &snapshot->mcu_temp);
            }
        } else if (strncmp(name, "temperature_sensor ", 19) == 0 ||
                   strncmp(name, "temperature_fan ", 16) == 0) {
            if (name_contains_ci(name, "host")) {
                read_sensor(object, &snapshot->host_temp);
            } else if (name_contains_ci(name, "mcu") || name_contains_ci(name, "mainboard") ||
                       name_contains_ci(name, "board")) {
                read_sensor(object, &snapshot->mcu_temp);
            }
        }
    }
}

static void merge_fan(yyjson_val *status, ps_snapshot *snapshot) {
    yyjson_val *fan = object_at(status, "fan");
    double speed = number_at(fan, "speed", NAN);
    if (!isfinite(speed) || speed < 0.0) {
        return;
    }
    if (speed > 1.0) {
        speed = 1.0;
    }
    snapshot->fan.present = true;
    snapshot->fan.percent = (float)(speed * 100.0);
}

static void merge_gcode_extras(yyjson_val *gcode, ps_snapshot *snapshot) {
    yyjson_val *origin = gcode == NULL ? NULL : yyjson_obj_get(gcode, "homing_origin");
    if (yyjson_is_arr(origin) && yyjson_arr_size(origin) >= 3) {
        yyjson_val *z = yyjson_arr_get(origin, 2);
        if (yyjson_is_num(z)) {
            double value = yyjson_get_num(z);
            if (isfinite(value) && value >= -10.0 && value <= 10.0) {
                snapshot->z_offset_present = true;
                snapshot->z_offset_mm = (float)value;
            }
        }
    }
}

static uint16_t clamp_layer(double value) {
    if (!isfinite(value) || value <= 0.0) {
        return 0;
    }
    return value > 65535.0 ? 65535u : (uint16_t)value;
}

static void merge_print_extras(yyjson_val *print_stats, ps_snapshot *snapshot) {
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

static void merge_excluded(yyjson_val *status, ps_snapshot *snapshot) {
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

static bool any_nonzero_color(yyjson_val *color_data) {
    size_t index;
    if (!yyjson_is_arr(color_data)) {
        return false;
    }
    for (index = 0; index < yyjson_arr_size(color_data); index++) {
        yyjson_val *entry = yyjson_arr_get(color_data, index);
        if (yyjson_is_num(entry)) {
            double value = yyjson_get_num(entry);
            if (isfinite(value) && value > 0.01) {
                return true;
            }
        } else if (yyjson_is_arr(entry)) {
            size_t channel;
            for (channel = 0; channel < yyjson_arr_size(entry); channel++) {
                yyjson_val *value = yyjson_arr_get(entry, channel);
                if (yyjson_is_num(value) && yyjson_get_num(value) > 0.01) {
                    return true;
                }
            }
        }
    }
    return false;
}

static void merge_light(yyjson_val *status, ps_snapshot *snapshot) {
    yyjson_obj_iter iterator;
    yyjson_val *key;
    if (!yyjson_is_obj(status)) {
        return;
    }
    iterator = yyjson_obj_iter_with(status);
    while ((key = yyjson_obj_iter_next(&iterator)) != NULL) {
        const char *name = yyjson_get_str(key);
        yyjson_val *object = yyjson_obj_iter_get_val(key);
        yyjson_val *color_data;
        double value;
        if (name == NULL || !yyjson_is_obj(object)) {
            continue;
        }
        if (!name_contains_ci(name, "light") && !name_contains_ci(name, "led") &&
            !name_contains_ci(name, "neopixel") && !name_contains_ci(name, "dotstar")) {
            continue;
        }
        color_data = yyjson_obj_get(object, "color_data");
        if (yyjson_is_arr(color_data)) {
            snapshot->light_present = true;
            snapshot->light_on = any_nonzero_color(color_data);
            snapshot->light_percent = snapshot->light_on ? 100u : 0u;
            return;
        }
        if (number_present(object, "value", &value) && value >= 0.0 && value <= 1.0) {
            snapshot->light_present = true;
            snapshot->light_percent = (uint8_t)(value * 100.0 + 0.5);
            snapshot->light_on = snapshot->light_percent > 0;
            return;
        }
    }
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
    merge_extruder_telemetry(status, snapshot);
    merge_sensors(status, snapshot);
    merge_fan(status, snapshot);
    merge_bed_mesh(status, snapshot);
    merge_excluded(status, snapshot);
    merge_light(status, snapshot);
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
        merge_print_extras(print_stats, snapshot);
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
        merge_gcode_extras(gcode, snapshot);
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
        merge_toolhead_telemetry(toolhead, snapshot);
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
