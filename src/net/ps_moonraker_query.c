#include "net/ps_moonraker.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core/ps_snapshot.h"
#include "net/ps_json.h"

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

static yyjson_val *object_at(yyjson_val *parent, const char *key) {
    yyjson_val *value = yyjson_obj_get(parent, key);
    return yyjson_is_obj(value) ? value : NULL;
}

static double number_at(yyjson_val *object, const char *key, double fallback) {
    yyjson_val *value = object == NULL ? NULL : yyjson_obj_get(object, key);
    if (!yyjson_is_num(value)) {
        return fallback;
    }
    return yyjson_get_num(value);
}

static bool string_at(yyjson_val *object, const char *key, char *out, size_t capacity) {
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

static uint32_t seconds_or_zero(double value) {
    if (!isfinite(value) || value <= 0.0) {
        return 0;
    }
    if (value > 4294967295.0) {
        return 4294967295u;
    }
    return (uint32_t)value;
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
            read_sensor(object, &snapshot->host_temp);
        } else if (strcmp(name, "mcu") == 0) {
            read_sensor(object, &snapshot->mcu_temp);
        } else if (strncmp(name, "temperature_sensor ", 19) == 0) {
            if (name_contains_ci(name, "host")) {
                read_sensor(object, &snapshot->host_temp);
            } else if (name_contains_ci(name, "mcu") || name_contains_ci(name, "mainboard") ||
                       name_contains_ci(name, "board")) {
                read_sensor(object, &snapshot->mcu_temp);
            }
        }
    }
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

static void read_heater(yyjson_val *status, const char *key, ps_heater_state *heater) {
    yyjson_val *object = object_at(status, key);
    if (object == NULL) {
        return;
    }
    heater->present = true;
    heater->current_c = (float)number_at(object, "temperature", 0.0);
    heater->target_c = (float)number_at(object, "target", 0.0);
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
    read_heater(status, "extruder", &snapshot->hotend);
    read_heater(status, "heater_bed", &snapshot->bed);
    read_heater(status, "chamber", &snapshot->chamber);
    if (!snapshot->chamber.present) {
        read_heater(status, "heater_chamber", &snapshot->chamber);
    }
    if (!snapshot->chamber.present) {
        read_heater(status, "temperature_sensor chamber", &snapshot->chamber);
    }
    read_sensors(status, snapshot);
    read_extras(status, print_stats, gcode_move, snapshot);
    if (print_stats != NULL) {
        if (string_at(print_stats, "state", state, sizeof(state))) {
            snapshot->state = ps_print_state_from_string(state);
        }
        (void)string_at(print_stats, "filename", snapshot->filename, sizeof(snapshot->filename));
        snapshot->print_duration_s = seconds_or_zero(number_at(print_stats, "print_duration", 0.0));
        snapshot->estimated_total_s =
            seconds_or_zero(number_at(print_stats, "total_duration", 0.0));
    }
    snapshot->progress =
        (float)number_at(display_status, "progress", number_at(virtual_sdcard, "progress", 0.0));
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
