#include "net/ps_moonraker.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "net/ps_moonraker_query_internal.h"

static yyjson_val *status_object(ps_json_doc *document) {
    yyjson_val *result;
    yyjson_val *status;
    if (!yyjson_is_obj(document->root)) {
        return NULL;
    }
    result = yyjson_obj_get(document->root, "result");
    status = yyjson_is_obj(result) ? yyjson_obj_get(result, "status") : NULL;
    return yyjson_is_obj(status) ? status : NULL;
}

static uint32_t seconds_or_zero(double value) {
    if (!isfinite(value) || value <= 0.0) {
        return 0;
    }
    if (value > 4294967295.0) {
        return 4294967295u;
    }
    return (uint32_t)value;
}

static void read_extras(yyjson_val *status, yyjson_val *print_stats, yyjson_val *gcode_move,
                        ps_snapshot *snapshot) {
    yyjson_val *fan = object_at(status, "fan");
    double speed = number_at(fan, "speed", NAN);
    yyjson_val *info = object_at(print_stats, "info");
    yyjson_val *origin = gcode_move == NULL ? NULL : yyjson_obj_get(gcode_move, "homing_origin");
    double used;
    if (isfinite(speed) && speed >= 0.0) {
        snapshot->fan.present = true;
        snapshot->fan.percent = (float)((speed > 1.0 ? 1.0 : speed) * 100.0);
    }
    used = number_at(print_stats, "filament_used", NAN);
    if (isfinite(used) && used >= 0.0) {
        snapshot->filament_used_valid = true;
        snapshot->filament_used_mm = used > 1.0e9 ? 1.0e9f : (float)used;
    }
    if (yyjson_is_obj(info)) {
        double total = number_at(info, "total_layer", NAN);
        double current = number_at(info, "current_layer", NAN);
        if (isfinite(total) && total > 0.0 && total <= 65535.0) {
            snapshot->layers_present = true;
            snapshot->total_layers = (uint16_t)total;
            snapshot->layer =
                isfinite(current) && current > 0.0 && current <= 65535.0 ? (uint16_t)current : 0;
        }
    }
    if (yyjson_is_arr(origin) && yyjson_arr_size(origin) >= 3 &&
        yyjson_is_num(yyjson_arr_get(origin, 2))) {
        double z = yyjson_get_num(yyjson_arr_get(origin, 2));
        if (isfinite(z) && z >= -10.0 && z <= 10.0) {
            snapshot->z_offset_present = true;
            snapshot->z_offset_mm = (float)z;
        }
    }
}

ps_err_t ps_parse_query(char *json, size_t length, ps_snapshot *snapshot) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *status;
    yyjson_val *print_stats;
    yyjson_val *display_status;
    yyjson_val *virtual_sdcard;
    yyjson_val *gcode_move;
    char state[32];
    char message[PS_MESSAGE_MAX];
    ps_err_t error;
    if (snapshot == NULL) {
        return PS_ERR_INVALID;
    }
    ps_snapshot_init(snapshot);
    snapshot->speed_factor = 1.0f;
    snapshot->flow_factor = 1.0f;
    error = ps_json_parse(json, length, arena, sizeof(arena), &document);
    if (error != PS_OK) {
        return error;
    }
    status = status_object(&document);
    if (status == NULL) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    print_stats = object_at(status, "print_stats");
    display_status = object_at(status, "display_status");
    virtual_sdcard = object_at(status, "virtual_sdcard");
    gcode_move = object_at(status, "gcode_move");
    ps_moonraker_query_read_thermal(status, snapshot);
    read_extras(status, print_stats, gcode_move, snapshot);
    ps_moonraker_query_read_motion(status, snapshot);
    if (print_stats != NULL) {
        if (string_at(print_stats, "state", state, sizeof(state))) {
            snapshot->state = ps_print_state_from_string(state);
        }
        (void)string_at(print_stats, "filename", snapshot->filename, sizeof(snapshot->filename));
        snapshot->print_duration_s = seconds_or_zero(number_at(print_stats, "print_duration", 0.0));
    }
    snapshot->progress =
        (float)number_at(display_status, "progress", number_at(virtual_sdcard, "progress", 0.0));
    if (isfinite(snapshot->progress) && snapshot->progress > 0.0f && snapshot->progress <= 1.0f &&
        snapshot->print_duration_s > 0) {
        snapshot->estimated_total_s =
            seconds_or_zero((double)snapshot->print_duration_s / snapshot->progress);
    } else {
        snapshot->estimated_total_s = 0;
    }
    message[0] = '\0';
    (void)string_at(print_stats, "message", message, sizeof(message));
    if (message[0] == '\0') {
        (void)string_at(display_status, "message", message, sizeof(message));
    }
    snprintf(snapshot->message, sizeof(snapshot->message), "%s", message);
    snapshot->file_position = seconds_or_zero(number_at(virtual_sdcard, "file_position", 0.0));
    snapshot->speed_factor = (float)number_at(gcode_move, "speed_factor", 1.0);
    snapshot->flow_factor = (float)number_at(gcode_move, "flow_factor", 1.0);
    if (!isfinite(snapshot->progress) || snapshot->progress < 0.0f || snapshot->progress > 1.0f ||
        ps_snapshot_validate(snapshot, NULL, 0) == false) {
        ps_json_release(&document);
        return PS_ERR_PROTOCOL;
    }
    ps_json_release(&document);
    return PS_OK;
}
