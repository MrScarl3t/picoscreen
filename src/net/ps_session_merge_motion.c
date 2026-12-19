/*
 * Purpose: Merges Motion limits, extruder telemetry, bed mesh and Z offset.
 * Ownership: Mutates only the supplied snapshot.
 * Threading: Single session owner thread.
 * Lifetime: Retains no JSON pointers.
 * Related: net/ps_session_merge.c, net/ps_session_merge_internal.h.
 */
#include "net/ps_session_merge_internal.h"

#include <math.h>

static yyjson_val *extruder_object(yyjson_val *status) {
    yyjson_val *value = object_at(status, "extruder");
    if (value != NULL) {
        return value;
    }
    value = first_prefixed(status, "extruder");
    return yyjson_is_obj(value) ? value : NULL;
}

void ps_session_merge_extruder_telemetry(yyjson_val *status, ps_snapshot *snapshot) {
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

void ps_session_merge_toolhead_telemetry(yyjson_val *toolhead, ps_snapshot *snapshot) {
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

void ps_session_merge_bed_mesh(yyjson_val *status, ps_snapshot *snapshot) {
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

void ps_session_merge_gcode_extras(yyjson_val *gcode, ps_snapshot *snapshot) {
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
