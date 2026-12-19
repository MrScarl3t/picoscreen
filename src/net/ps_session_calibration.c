/*
 * Purpose: Parses and stores Moonraker calibration configuration.
 * Ownership: Owns bounded per-session calibration slots.
 * Threading: Called from the single session owner thread.
 * Lifetime: Returned calibration belongs to the session and remains valid until reset.
 * Related: net/ps_session_merge.c, net/ps_session_internal.h.
 */
#include "net/ps_session_merge_internal.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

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

ps_calibration *ps_session_calibration_prepare(ps_session *session) {
    cal_slot *slot = cal_slot_for(session, true);
    if (slot->seq != session->snapshot.sequence) {
        memset(&slot->cal, 0, sizeof(slot->cal));
        slot->seq = session->snapshot.sequence;
    }
    return &slot->cal;
}

void ps_session_calibration_commit(ps_session *session) {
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

void ps_session_merge_configfile(yyjson_val *status, ps_calibration *cal) {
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
