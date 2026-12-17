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
#include "net/ps_session_merge.h"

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

#define PS_CAL_SLOTS 4

typedef struct cal_slot {
    const ps_session *session;
    uint64_t seq;
    ps_calibration cal;
} cal_slot;

static cal_slot s_cal_slots[PS_CAL_SLOTS];

static cal_slot *cal_slot_for(const ps_session *session, bool create) {
    size_t index;
    cal_slot *slot = NULL;
    for (index = 0; index < PS_CAL_SLOTS; index++) {
        if (s_cal_slots[index].session == session) {
            return &s_cal_slots[index];
        }
        if (create && s_cal_slots[index].session == NULL && slot == NULL) {
            slot = &s_cal_slots[index];
        }
    }
    if (!create) {
        return NULL;
    }
    if (slot == NULL) {
        slot = &s_cal_slots[0];
    }
    memset(slot, 0, sizeof(*slot));
    slot->session = session;
    return slot;
}

static ps_calibration *calibration_prepare(ps_session *session) {
    cal_slot *slot = cal_slot_for(session, true);
    if (slot->seq != session->snapshot.sequence) {
        memset(&slot->cal, 0, sizeof(slot->cal));
        slot->seq = session->snapshot.sequence;
    }
    return &slot->cal;
}

static void calibration_commit(ps_session *session) {
    cal_slot *slot = cal_slot_for(session, false);
    if (slot != NULL) {
        slot->seq = session->snapshot.sequence;
    }
}

const ps_calibration *ps_session_calibration_get(const ps_session *session) {
    cal_slot *slot = cal_slot_for(session, false);
    return slot == NULL ? NULL : &slot->cal;
}

void ps_session_calibration_reset_cfg(ps_session *session) {
    cal_slot *slot;
    if (session == NULL) {
        return;
    }
    slot = cal_slot_for(session, true);
    memset(&slot->cal, 0, sizeof(slot->cal));
    slot->seq = session->snapshot.sequence;
}

ps_calibration *ps_session_calibration_edit(ps_session *session) {
    cal_slot *slot;
    if (session == NULL) {
        return NULL;
    }
    slot = cal_slot_for(session, true);
    slot->seq = session->snapshot.sequence;
    return &slot->cal;
}

static yyjson_val *cal_section(yyjson_val *configfile, const char *name) {
    yyjson_val *settings = object_at(configfile, "settings");
    yyjson_val *config = object_at(configfile, "config");
    yyjson_val *section = object_at(settings, name);
    return section != NULL ? section : object_at(config, name);
}

static yyjson_val *object_field(yyjson_val *parent, const char *key) {
    return parent == NULL ? NULL : yyjson_obj_get(parent, key);
}

static yyjson_val *cal_value(yyjson_val *configfile, const char *section, const char *key) {
    yyjson_val *value = object_field(object_at(object_at(configfile, "settings"), section), key);
    if (value != NULL) {
        return value;
    }
    return object_field(object_at(object_at(configfile, "config"), section), key);
}

static bool cal_string(yyjson_val *configfile, const char *section, const char *key, char *out,
                       size_t capacity) {
    yyjson_val *value = cal_value(configfile, section, key);
    const char *text;
    size_t length;
    if (out == NULL || capacity == 0 || !yyjson_is_str(value)) {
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

static bool cal_number(yyjson_val *configfile, const char *section, const char *key, double lo,
                       double hi, float *out) {
    yyjson_val *value = cal_value(configfile, section, key);
    double number;
    if (out == NULL || !yyjson_is_num(value)) {
        return false;
    }
    number = yyjson_get_num(value);
    if (!isfinite(number) || number < lo || number > hi) {
        return false;
    }
    *out = (float)number;
    return true;
}

static bool cal_pair(yyjson_val *configfile, const char *section, const char *key, double lo,
                     double hi, float *first, float *second) {
    yyjson_val *value = cal_value(configfile, section, key);
    yyjson_val *a;
    yyjson_val *b;
    double x;
    double y;
    if (!yyjson_is_arr(value) || yyjson_arr_size(value) < 2) {
        return false;
    }
    a = yyjson_arr_get(value, 0);
    b = yyjson_arr_get(value, 1);
    if (!yyjson_is_num(a) || !yyjson_is_num(b)) {
        return false;
    }
    x = yyjson_get_num(a);
    y = yyjson_get_num(b);
    if (!isfinite(x) || !isfinite(y) || x < lo || x > hi || y < lo || y > hi) {
        return false;
    }
    *first = (float)x;
    *second = (float)y;
    return true;
}

static bool cal_count(yyjson_val *configfile, const char *section, const char *key, uint16_t *first,
                      uint16_t *second) {
    float x;
    float y;
    if (!cal_pair(configfile, section, key, 1.0, 64.0, &x, &y)) {
        return false;
    }
    *first = (uint16_t)(x + 0.5f);
    *second = (uint16_t)(y + 0.5f);
    return true;
}

static void parse_bed_mesh_cfg(yyjson_val *configfile, ps_calibration *cal) {
    if (cal_section(configfile, "bed_mesh") == NULL) {
        return;
    }
    cal->bed_mesh_present = true;
    cal->mesh_min_valid = cal_pair(configfile, "bed_mesh", "mesh_min", -1000.0, 1000.0,
                                   &cal->mesh_min_x, &cal->mesh_min_y);
    cal->mesh_max_valid = cal_pair(configfile, "bed_mesh", "mesh_max", -1000.0, 1000.0,
                                   &cal->mesh_max_x, &cal->mesh_max_y);
    cal->mesh_count_valid =
        cal_count(configfile, "bed_mesh", "probe_count", &cal->probe_count_x, &cal->probe_count_y);
    (void)cal_string(configfile, "bed_mesh", "algorithm", cal->mesh_algorithm,
                     sizeof(cal->mesh_algorithm));
}

static void parse_shaper_cfg(yyjson_val *configfile, ps_calibration *cal) {
    char type[PS_CAL_STRING_MAX];
    float freq = 0.0f;
    bool type_ok;
    bool freq_ok;
    if (cal_section(configfile, "input_shaper") == NULL) {
        return;
    }
    cal->input_shaper_present = true;
    type[0] = '\0';
    type_ok = cal_string(configfile, "input_shaper", "shaper_type_x", type, sizeof(type)) &&
              type[0] != '\0';
    if (type_ok) {
        snprintf(cal->shaper_type_x, sizeof(cal->shaper_type_x), "%s", type);
    }
    freq_ok = cal_number(configfile, "input_shaper", "shaper_freq_x", 0.01, 1000.0, &freq);
    if (freq_ok) {
        cal->shaper_freq_x = freq;
    }
    cal->shaper_x_valid = type_ok && freq_ok;

    type[0] = '\0';
    freq = 0.0f;
    type_ok = cal_string(configfile, "input_shaper", "shaper_type_y", type, sizeof(type)) &&
              type[0] != '\0';
    if (type_ok) {
        snprintf(cal->shaper_type_y, sizeof(cal->shaper_type_y), "%s", type);
    }
    freq_ok = cal_number(configfile, "input_shaper", "shaper_freq_y", 0.01, 1000.0, &freq);
    if (freq_ok) {
        cal->shaper_freq_y = freq;
    }
    cal->shaper_y_valid = type_ok && freq_ok;
}

static void parse_probe_cfg(yyjson_val *configfile, ps_calibration *cal) {
    static const char *const SECTIONS[] = {"load_cell_probe", "probe", "manual_probe"};
    size_t index;
    for (index = 0; index < sizeof(SECTIONS) / sizeof(SECTIONS[0]); index++) {
        const char *name = SECTIONS[index];
        float offset;
        if (cal_section(configfile, name) == NULL) {
            continue;
        }
        if (!cal->probe_present) {
            cal->probe_present = true;
            snprintf(cal->probe_section, sizeof(cal->probe_section), "%s", name);
        }
        if (!cal->probe_z_valid && cal_number(configfile, name, "z_offset", -10.0, 10.0, &offset)) {
            cal->probe_z_valid = true;
            cal->probe_z_offset = offset;
            snprintf(cal->probe_section, sizeof(cal->probe_section), "%s", name);
        }
    }
}

static void parse_heater_cfg(yyjson_val *configfile, ps_calibration *cal) {
    if (cal_section(configfile, "extruder") != NULL) {
        cal->extruder_present = true;
        (void)cal_string(configfile, "extruder", "control", cal->extruder_control,
                         sizeof(cal->extruder_control));
        cal->extruder_pa_valid =
            cal_number(configfile, "extruder", "pressure_advance", 0.0, 10.0, &cal->extruder_pa);
        cal->extruder_nozzle_valid = cal_number(configfile, "extruder", "nozzle_diameter", 0.01,
                                                10.0, &cal->extruder_nozzle);
        cal->extruder_max_temp_valid =
            cal_number(configfile, "extruder", "max_temp", 0.0, 500.0, &cal->extruder_max_temp);
    }
    if (cal_section(configfile, "heater_bed") == NULL) {
        return;
    }
    cal->bed_present = true;
    (void)cal_string(configfile, "heater_bed", "control", cal->bed_control,
                     sizeof(cal->bed_control));
    {
        float kp;
        float ki;
        float kd;
        if (cal_number(configfile, "heater_bed", "pid_kp", -100000.0, 100000.0, &kp) &&
            cal_number(configfile, "heater_bed", "pid_ki", -100000.0, 100000.0, &ki) &&
            cal_number(configfile, "heater_bed", "pid_kd", -100000.0, 100000.0, &kd)) {
            cal->bed_pid_valid = true;
            cal->pid_kp = kp;
            cal->pid_ki = ki;
            cal->pid_kd = kd;
        }
    }
    cal->bed_max_temp_valid =
        cal_number(configfile, "heater_bed", "max_temp", 0.0, 500.0, &cal->bed_max_temp);
}

static void merge_configfile(yyjson_val *status, ps_calibration *cal) {
    yyjson_val *configfile = object_at(status, "configfile");
    if (configfile == NULL) {
        return;
    }
    if (object_at(configfile, "settings") == NULL && object_at(configfile, "config") == NULL) {
        return;
    }
    memset(cal, 0, sizeof(*cal));
    cal->seen = true;
    parse_bed_mesh_cfg(configfile, cal);
    parse_shaper_cfg(configfile, cal);
    parse_probe_cfg(configfile, cal);
    parse_heater_cfg(configfile, cal);
}

static void merge_status_object(ps_session *session, yyjson_val *status) {
    ps_snapshot *snapshot = &session->snapshot;
    ps_calibration *cal = calibration_prepare(session);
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
    merge_configfile(status, cal);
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
    calibration_commit(session);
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
