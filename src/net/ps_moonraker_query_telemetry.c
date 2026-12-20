/*
 * Purpose: Parses query response temperatures, sensors, motion limits and mesh.
 * Ownership: Mutates only the supplied snapshot.
 * Threading: Single caller thread.
 * Lifetime: Retains no JSON pointers.
 * Related: net/ps_moonraker_query.c, net/ps_moonraker_query_internal.h.
 */
#include "net/ps_moonraker_query_internal.h"
#include "net/ps_sensor_parse.h"
#include <math.h>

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
    yyjson_val *field;
    double value;
    if (extruder == NULL) {
        return;
    }
    field = yyjson_obj_get(extruder, "pressure_advance");
    if (!yyjson_is_num(field)) {
        return;
    }
    value = yyjson_get_num(field);
    if (isfinite(value) && value >= 0.0 && value <= 10.0) {
        snapshot->pressure_advance_valid = true;
        snapshot->pressure_advance = (float)value;
    } else {
        snapshot->pressure_advance_valid = false;
    }
}

static void merge_toolhead_telemetry(yyjson_val *toolhead, ps_snapshot *snapshot) {
    yyjson_val *field;
    double value;
    if (toolhead == NULL) {
        return;
    }
    field = yyjson_obj_get(toolhead, "max_accel");
    if (yyjson_is_num(field)) {
        value = yyjson_get_num(field);
        if (isfinite(value) && value >= 0.0 && value <= 1.0e6) {
            snapshot->max_accel_valid = true;
            snapshot->max_accel = (float)value;
        } else {
            snapshot->max_accel_valid = false;
        }
    }
    field = yyjson_obj_get(toolhead, "max_velocity");
    if (yyjson_is_num(field)) {
        value = yyjson_get_num(field);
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

static void read_sensors(yyjson_val *status, ps_snapshot *snapshot) {
    yyjson_obj_iter iterator;
    yyjson_val *key;
    iterator = yyjson_obj_iter_with(status);
    while ((key = yyjson_obj_iter_next(&iterator)) != NULL) {
        const char *name = yyjson_get_str(key);
        yyjson_val *object = yyjson_obj_iter_get_val(key);
        if (name == NULL || !yyjson_is_obj(object)) {
            continue;
        }
        if (is_temperature_host(name)) {
            (void)read_sensor(object, &snapshot->host_temp);
        } else if (strcmp(name, "mcu") == 0) {
            apply_mcu_sensor(object, name, snapshot);
        } else if (strncmp(name, "temperature_sensor ", 19) == 0) {
            if (ps_contains_ci(name, "host")) {
                (void)read_sensor(object, &snapshot->host_temp);
            } else {
                apply_mcu_sensor(object, name, snapshot);
            }
        }
    }
}

static void read_heater(yyjson_val *status, const char *key, ps_heater_state *heater) {
    yyjson_val *object = object_at(status, key);
    if (object == NULL) {
        return;
    }
    heater->present = true;
    heater->current_c = (float)number_at(object, "temperature", 0.0);
    heater->target_c = (float)number_at(object, "target", 0.0);
}

static const char *dynamic_chamber_key(yyjson_val *status) {
    static const char *const PREFIXES[] = {"temperature_sensor ", "heater_generic "};
    size_t prefix;
    if (!yyjson_is_obj(status)) {
        return NULL;
    }
    for (prefix = 0; prefix < sizeof(PREFIXES) / sizeof(PREFIXES[0]); prefix++) {
        size_t prefix_length = strlen(PREFIXES[prefix]);
        yyjson_obj_iter iterator = yyjson_obj_iter_with(status);
        yyjson_val *key;
        while ((key = yyjson_obj_iter_next(&iterator)) != NULL) {
            const char *name = yyjson_get_str(key);
            yyjson_val *object = yyjson_obj_iter_get_val(key);
            if (name == NULL || !yyjson_is_obj(object)) {
                continue;
            }
            if (strncmp(name, PREFIXES[prefix], prefix_length) == 0 &&
                strstr(name + prefix_length, "chamber") != NULL) {
                return name;
            }
        }
    }
    return NULL;
}

void ps_moonraker_query_read_thermal(yyjson_val *status, ps_snapshot *snapshot) {
    read_heater(status, "extruder", &snapshot->hotend);
    read_heater(status, "heater_bed", &snapshot->bed);
    read_heater(status, "chamber", &snapshot->chamber);
    if (!snapshot->chamber.present) {
        read_heater(status, "heater_chamber", &snapshot->chamber);
    }
    if (!snapshot->chamber.present) {
        read_heater(status, "temperature_sensor chamber", &snapshot->chamber);
    }
    if (!snapshot->chamber.present) {
        const char *chamber = dynamic_chamber_key(status);
        if (chamber != NULL) {
            read_heater(status, chamber, &snapshot->chamber);
        }
    }
    read_sensors(status, snapshot);
}

void ps_moonraker_query_read_motion(yyjson_val *status, ps_snapshot *snapshot) {
    merge_extruder_telemetry(status, snapshot);
    merge_toolhead_telemetry(object_at(status, "toolhead"), snapshot);
    merge_bed_mesh(status, snapshot);
}
