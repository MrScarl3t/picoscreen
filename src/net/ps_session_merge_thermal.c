/*
 * Purpose: Merges Heaters, host and MCU temperatures, fan and lights.
 * Ownership: Mutates only the supplied snapshot.
 * Threading: Single session owner thread.
 * Lifetime: Retains no JSON pointers.
 * Related: net/ps_session_merge.c, net/ps_session_merge_internal.h.
 */
#include "net/ps_session_merge_internal.h"

#include <math.h>

static yyjson_val *chamber_object(yyjson_val *status) {
    static const char *const NAMES[] = {"chamber", "heater_chamber", "temperature_sensor chamber"};
    static const char *const PREFIXES[] = {"temperature_sensor ", "heater_generic "};
    size_t index;
    size_t prefix;
    for (index = 0; index < sizeof(NAMES) / sizeof(NAMES[0]); index++) {
        yyjson_val *value = object_at(status, NAMES[index]);
        if (value != NULL) {
            return value;
        }
    }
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
                return object;
            }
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

static bool read_sensor(yyjson_val *object, ps_sensor_state *sensor) {
    double value = number_at(object, "temperature", NAN);
    if (isfinite(value) && value >= -100.0 && value <= 500.0) {
        sensor->present = true;
        sensor->current_c = (float)value;
        return true;
    }
    return false;
}

static bool is_temperature_host(const char *name) {
    return strncmp(name, "temperature_host", 16) == 0 && (name[16] == '\0' || name[16] == ' ');
}

static int mcu_sensor_priority(const char *name) {
    if (strcmp(name, "mcu") == 0 || strcmp(name, "temperature_sensor mcu_temp") == 0 ||
        strcmp(name, "temperature_sensor mcu") == 0 ||
        strcmp(name, "temperature_sensor mainboard") == 0 ||
        strcmp(name, "temperature_sensor mainboard_temp") == 0) {
        return 3;
    }
    if (name_contains_ci(name, "nozzle") && name_contains_ci(name, "mcu")) {
        return 1;
    }
    if (name_contains_ci(name, "mcu") || name_contains_ci(name, "mainboard") ||
        name_contains_ci(name, "board")) {
        return 2;
    }
    return 0;
}

static void apply_mcu_sensor(yyjson_val *object, const char *name, ps_snapshot *snapshot) {
    int priority = mcu_sensor_priority(name);
    if (priority <= 0 || priority < (int)snapshot->mcu_temp_priority) {
        return;
    }
    if (read_sensor(object, &snapshot->mcu_temp) && priority > (int)snapshot->mcu_temp_priority) {
        snapshot->mcu_temp_priority = (uint8_t)priority;
    }
}

void ps_session_merge_sensors(yyjson_val *status, ps_snapshot *snapshot) {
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
            (void)read_sensor(object, &snapshot->host_temp);
        } else if (strcmp(name, "mcu") == 0) {
            /* Some Kalico builds expose a direct MCU temperature; harmless if absent. */
            apply_mcu_sensor(object, name, snapshot);
        } else if (strncmp(name, "temperature_sensor ", 19) == 0 ||
                   strncmp(name, "temperature_fan ", 16) == 0) {
            if (name_contains_ci(name, "host")) {
                (void)read_sensor(object, &snapshot->host_temp);
            } else {
                apply_mcu_sensor(object, name, snapshot);
            }
        }
    }
}

void ps_session_merge_fan(yyjson_val *status, ps_snapshot *snapshot) {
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

void ps_session_merge_light(yyjson_val *status, ps_snapshot *snapshot) {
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
        if (strncmp(name, "led ", 4) != 0 && strcmp(name, "led") != 0 &&
            strncmp(name, "neopixel ", 9) != 0 && strncmp(name, "dotstar ", 8) != 0 &&
            !(strncmp(name, "output_pin ", 11) == 0 && name_contains_ci(name + 11, "light"))) {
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

void ps_session_merge_heaters(yyjson_val *status, ps_snapshot *snapshot) {
    merge_heater(extruder_object(status), &snapshot->hotend);
    merge_heater(object_at(status, "heater_bed"), &snapshot->bed);
    merge_heater(chamber_object(status), &snapshot->chamber);
}
