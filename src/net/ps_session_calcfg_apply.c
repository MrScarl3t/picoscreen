/*
 * Purpose: Applies parsed raw Klipper INI keys into ps_calibration fields.
 * Ownership: Writes into caller-owned ctx->cal; copies bounded values only.
 * Threading: Single session owner thread; no globals or allocation.
 * Lifetime: Consumes line text immediately; retains no pointers.
 * Related: net/ps_session_calcfg.c, net/ps_session_calcfg_internal.h.
 */
#include "net/ps_session_calcfg_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool eq_ci(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return false;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool starts_ci(const char *text, const char *prefix) {
    while (*prefix != '\0') {
        if (*text == '\0' || tolower((unsigned char)*text) != tolower((unsigned char)*prefix)) {
            return false;
        }
        text++;
        prefix++;
    }
    return true;
}

static void copy_value(char *out, size_t cap, const char *value) {
    size_t length;
    if (out == NULL || cap == 0) {
        return;
    }
    while (*value == ' ' || *value == '\t') {
        value++;
    }
    length = strlen(value);
    while (length > 0 && (value[length - 1] == ' ' || value[length - 1] == '\t')) {
        length--;
    }
    if (length >= 2 && value[0] == '"' && value[length - 1] == '"') {
        value++;
        length -= 2;
    }
    if (length >= cap) {
        length = cap - 1;
    }
    memcpy(out, value, length);
    out[length] = '\0';
}

static bool parse_float(const char *text, float *out) {
    char *end = NULL;
    double value;
    while (*text == ' ' || *text == '\t') {
        text++;
    }
    if (*text == '\0') {
        return false;
    }
    value = strtod(text, &end);
    if (end == text || !isfinite(value)) {
        return false;
    }
    while (*end == ' ' || *end == '\t' || *end == ',') {
        end++;
    }
    if (*end != '\0') {
        return false;
    }
    *out = (float)value;
    return true;
}

static bool parse_pair(const char *text, float *first, float *second) {
    char *end = NULL;
    char *tail = NULL;
    double a;
    double b;
    while (*text == ' ' || *text == '\t' || *text == '[') {
        text++;
    }
    if (*text == '\0') {
        return false;
    }
    a = strtod(text, &end);
    if (end == text || !isfinite(a)) {
        return false;
    }
    while (*end == ' ' || *end == '\t' || *end == ',') {
        end++;
    }
    b = strtod(end, &tail);
    if (tail == end || !isfinite(b)) {
        return false;
    }
    while (*tail == ' ' || *tail == '\t' || *tail == ']') {
        tail++;
    }
    if (*tail != '\0') {
        return false;
    }
    *first = (float)a;
    *second = (float)b;
    return true;
}

int ps_calcfg_section_for(const char *name) {
    if (eq_ci(name, "bed_mesh")) {
        return PS_CALCFG_SEC_BED_MESH;
    }
    if (eq_ci(name, "input_shaper")) {
        return PS_CALCFG_SEC_SHAPER;
    }
    if (eq_ci(name, "load_cell_probe") || eq_ci(name, "probe") || eq_ci(name, "manual_probe")) {
        return PS_CALCFG_SEC_PROBE;
    }
    if (eq_ci(name, "extruder") || starts_ci(name, "extruder ")) {
        return PS_CALCFG_SEC_EXTRUDER;
    }
    if (eq_ci(name, "heater_bed")) {
        return PS_CALCFG_SEC_HEATER_BED;
    }
    return PS_CALCFG_SEC_NONE;
}

static int probe_rank(const char *name) {
    if (eq_ci(name, "load_cell_probe")) {
        return 3;
    }
    if (eq_ci(name, "probe")) {
        return 2;
    }
    return eq_ci(name, "manual_probe") ? 1 : 0;
}

void ps_calcfg_flush_pid(ps_calcfg_ctx *ctx) {
    ps_calibration *cal = ctx->cal;
    if (ctx->pid.has_kp && ctx->pid.has_ki && ctx->pid.has_kd) {
        cal->bed_pid_valid = true;
        cal->pid_kp = ctx->pid.kp;
        cal->pid_ki = ctx->pid.ki;
        cal->pid_kd = ctx->pid.kd;
    }
    memset(&ctx->pid, 0, sizeof(ctx->pid));
}

void ps_calcfg_apply_bed_mesh(ps_calcfg_ctx *ctx, const char *key, const char *value) {
    ps_calibration *cal = ctx->cal;
    float a;
    float b;
    if (eq_ci(key, "mesh_min")) {
        cal->mesh_min_valid = parse_pair(value, &a, &b) && a >= -1000.0f && a <= 1000.0f &&
                              b >= -1000.0f && b <= 1000.0f;
        if (cal->mesh_min_valid) {
            cal->mesh_min_x = a;
            cal->mesh_min_y = b;
        }
    } else if (eq_ci(key, "mesh_max")) {
        cal->mesh_max_valid = parse_pair(value, &a, &b) && a >= -1000.0f && a <= 1000.0f &&
                              b >= -1000.0f && b <= 1000.0f;
        if (cal->mesh_max_valid) {
            cal->mesh_max_x = a;
            cal->mesh_max_y = b;
        }
    } else if (eq_ci(key, "probe_count")) {
        bool ok = parse_pair(value, &a, &b);
        if (!ok && parse_float(value, &a)) {
            b = a;
            ok = true;
        }
        cal->mesh_count_valid = ok && a >= 1.0f && a <= 64.0f && b >= 1.0f && b <= 64.0f;
        if (cal->mesh_count_valid) {
            cal->probe_count_x = (uint16_t)(a + 0.5f);
            cal->probe_count_y = (uint16_t)(b + 0.5f);
        }
    } else if (eq_ci(key, "algorithm")) {
        copy_value(cal->mesh_algorithm, sizeof(cal->mesh_algorithm), value);
    }
}

void ps_calcfg_apply_shaper(ps_calcfg_ctx *ctx, const char *key, const char *value) {
    ps_calibration *cal = ctx->cal;
    float freq;
    if (eq_ci(key, "shaper_type_x")) {
        copy_value(cal->shaper_type_x, sizeof(cal->shaper_type_x), value);
    } else if (eq_ci(key, "shaper_type_y")) {
        copy_value(cal->shaper_type_y, sizeof(cal->shaper_type_y), value);
    } else if (eq_ci(key, "shaper_freq_x")) {
        if (parse_float(value, &freq) && freq >= 0.01f && freq <= 1000.0f) {
            cal->shaper_freq_x = freq;
        }
    } else if (eq_ci(key, "shaper_freq_y")) {
        if (parse_float(value, &freq) && freq >= 0.01f && freq <= 1000.0f) {
            cal->shaper_freq_y = freq;
        }
    } else if (eq_ci(key, "shaper_type")) {
        copy_value(cal->shaper_type_x, sizeof(cal->shaper_type_x), value);
        copy_value(cal->shaper_type_y, sizeof(cal->shaper_type_y), value);
    } else if (eq_ci(key, "shaper_freq")) {
        if (parse_float(value, &freq) && freq >= 0.01f && freq <= 1000.0f) {
            cal->shaper_freq_x = freq;
            cal->shaper_freq_y = freq;
        }
    }
}

void ps_calcfg_apply_probe(ps_calcfg_ctx *ctx, const char *section, const char *key,
                           const char *value) {
    ps_calibration *cal = ctx->cal;
    float offset;
    if (!eq_ci(key, "z_offset") || !parse_float(value, &offset) || offset < -10.0f ||
        offset > 10.0f) {
        return;
    }
    if (!cal->probe_z_valid || probe_rank(section) >= probe_rank(cal->probe_section)) {
        cal->probe_z_valid = true;
        cal->probe_z_offset = offset;
        copy_value(cal->probe_section, sizeof(cal->probe_section), section);
    }
}

void ps_calcfg_apply_extruder(ps_calcfg_ctx *ctx, const char *key, const char *value) {
    ps_calibration *cal = ctx->cal;
    float number;
    if (eq_ci(key, "control")) {
        copy_value(cal->extruder_control, sizeof(cal->extruder_control), value);
    } else if (eq_ci(key, "pressure_advance") && parse_float(value, &number) && number >= 0.0f &&
               number <= 10.0f) {
        cal->extruder_pa_valid = true;
        cal->extruder_pa = number;
    } else if (eq_ci(key, "nozzle_diameter") && parse_float(value, &number) && number >= 0.01f &&
               number <= 10.0f) {
        cal->extruder_nozzle_valid = true;
        cal->extruder_nozzle = number;
    } else if (eq_ci(key, "max_temp") && parse_float(value, &number) && number >= 0.0f &&
               number <= 500.0f) {
        cal->extruder_max_temp_valid = true;
        cal->extruder_max_temp = number;
    }
}

void ps_calcfg_apply_heater(ps_calcfg_ctx *ctx, const char *key, const char *value) {
    ps_calibration *cal = ctx->cal;
    float number;
    if (eq_ci(key, "control")) {
        copy_value(cal->bed_control, sizeof(cal->bed_control), value);
    } else if (eq_ci(key, "pid_kp") && parse_float(value, &number) && number >= -100000.0f &&
               number <= 100000.0f) {
        ctx->pid.has_kp = true;
        ctx->pid.kp = number;
    } else if (eq_ci(key, "pid_ki") && parse_float(value, &number) && number >= -100000.0f &&
               number <= 100000.0f) {
        ctx->pid.has_ki = true;
        ctx->pid.ki = number;
    } else if (eq_ci(key, "pid_kd") && parse_float(value, &number) && number >= -100000.0f &&
               number <= 100000.0f) {
        ctx->pid.has_kd = true;
        ctx->pid.kd = number;
    } else if (eq_ci(key, "max_temp") && parse_float(value, &number) && number >= 0.0f &&
               number <= 500.0f) {
        cal->bed_max_temp_valid = true;
        cal->bed_max_temp = number;
    }
}
