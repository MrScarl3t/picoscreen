/*
 * Purpose: Checks intent parameters, string safety and numeric bounds.
 * Ownership: Reads the caller-owned intent only.
 * Threading: Pure validation; no I/O or shared mutable state.
 * Lifetime: No allocation; inputs are borrowed during the call.
 * Related: core/ps_intent_validate.c, core/ps_intent_validate_internal.h.
 */
#include "core/ps_intent_validate_internal.h"

#include <math.h>
#include <string.h>

static bool object_name_ok(const char *name) {
    size_t index;
    if (name == NULL || name[0] == '\0') {
        return false;
    }
    for (index = 0; index < PS_NAME_MAX; index++) {
        unsigned char character = (unsigned char)name[index];
        if (character == '\0') {
            break;
        }
        if (character < 0x20u || character == 0x7fu || character == '"' || character == '\\' ||
            character == '/' || character == '\r' || character == '\n') {
            return false;
        }
    }
    return index > 0 && index < PS_NAME_MAX;
}

static bool filename_ok(const char *name, size_t cap) {
    size_t index;
    if (name == NULL) {
        return false;
    }
    for (index = 0; index < cap; index++) {
        unsigned char character = (unsigned char)name[index];
        if (character == '\0') {
            break;
        }
        if (character < 0x20u || character == 0x7fu || character == '/' || character == '\\' ||
            character == '"' || character == '\'') {
            return false;
        }
    }
    if (index == 0 || index >= cap) {
        return false;
    }
    return strcmp(name, ".") != 0 && strcmp(name, "..") != 0;
}

/* Validates a print/queue target: gcode-root relative or "usb/" root prefixed. */
static bool print_target_ok(const char *path, size_t cap) {
    size_t index;
    size_t length = 0;
    size_t segment = 0;
    if (path == NULL || path[0] == '\0') {
        return false;
    }
    for (length = 0; length < cap && path[length] != '\0'; length++) {
        unsigned char character = (unsigned char)path[length];
        if (character < 0x20u || character == 0x7fu || character == '\\' || character == '"' ||
            character == '\'' || character == ':') {
            return false;
        }
    }
    if (length == 0 || length >= cap) {
        return false;
    }
    for (index = 0; index <= length; index++) {
        size_t segment_length;
        if (index < length && path[index] != '/') {
            continue;
        }
        segment_length = index - segment;
        if (segment_length == 0 || (segment_length == 1 && path[segment] == '.') ||
            (segment_length == 2 && path[segment] == '.' && path[segment + 1] == '.')) {
            return false;
        }
        segment = index + 1;
    }
    return strcmp(path, "gcodes") != 0 && strcmp(path, "usb") != 0;
}

static bool path_prefix_ok(const char *path, const char *prefix) {
    size_t prefix_length = strlen(prefix);
    size_t length = 0;
    size_t segment = 0;
    size_t index;
    if (path == NULL || path[0] == '\0') {
        return false;
    }
    if (strncmp(path, prefix, prefix_length) != 0 || path[prefix_length] == '\0') {
        return false;
    }
    for (length = 0; length < PS_INTENT_PATH_MAX && path[length] != '\0'; length++) {
        unsigned char character = (unsigned char)path[length];
        if (character < 0x20u || character == 0x7fu || character == '\\' || character == '"') {
            return false;
        }
    }
    if (length == 0 || length >= PS_INTENT_PATH_MAX) {
        return false;
    }
    for (index = 0; index <= length; index++) {
        size_t segment_length;
        if (index < length && path[index] != '/') {
            continue;
        }
        segment_length = index - segment;
        if (segment_length == 0 ||
            (segment_length == 2 && path[segment] == '.' && path[segment + 1] == '.')) {
            return false;
        }
        segment = index + 1;
    }
    return true;
}

ps_err_t ps_intent_check_levels(const ps_command_intent *intent) {
    if (intent->kind == PS_INTENT_SET_FAN || intent->kind == PS_INTENT_SET_LIGHT) {
        return intent->data.level.index <= PS_INTENT_MAX_LEVEL_INDEX &&
                       intent->data.level.percent <= 100u
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_TUNE_SPEED || intent->kind == PS_INTENT_TUNE_FLOW) {
        return intent->data.tune.percent >= 1u && intent->data.tune.percent <= PS_INTENT_MAX_PERCENT
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_TUNE_LIMIT) {
        float lo, hi;
        float value = intent->data.tune_limit.value;
        return ps_intent_tune_limit_bounds(intent->data.tune_limit.kind, &lo, &hi) &&
                       isfinite(value) && value >= lo && value <= hi
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_TUNE_ZOFFSET) {
        return isfinite(intent->data.zoffset.delta_mm) &&
                       fabsf(intent->data.zoffset.delta_mm) <= PS_INTENT_MAX_ZOFFSET_MM &&
                       intent->data.zoffset.delta_mm != 0.0f
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_ESTOP) {
        return intent->data.estop.mode <= PS_ESTOP_HARD ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_PRINT_START) {
        return !intent->data.print_start.truncated &&
                       print_target_ok(intent->data.print_start.filename,
                                       sizeof(intent->data.print_start.filename))
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_SET_SPOOL) {
        return intent->data.set_spool.spool_id <= PS_INTENT_MAX_SPOOL_ID ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_SELECT_TOOL) {
        return intent->data.select_tool.tool < 8u ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_PID_CALIBRATE || intent->kind == PS_INTENT_MPC_CALIBRATE) {
        float limit;
        float target = intent->data.calibrate.target_c;
        if (intent->data.calibrate.target == PS_HEATER_TOOLHEAD) {
            limit = PS_INTENT_MAX_TOOLHEAD_C;
        } else if (intent->data.calibrate.target == PS_HEATER_BED) {
            limit = PS_INTENT_MAX_BED_C;
        } else if (intent->data.calibrate.target == PS_HEATER_CHAMBER) {
            limit = PS_INTENT_MAX_CHAMBER_C;
        } else {
            return PS_ERR_INVALID;
        }
        return isfinite(target) && target > 0.0f && target <= limit ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_POWER_TOGGLE) {
        return filename_ok(intent->data.power.device, sizeof(intent->data.power.device))
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_UPDATE_COMPONENT) {
        return filename_ok(intent->data.update.name, sizeof(intent->data.update.name))
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_QUEUE_ADD) {
        return !intent->data.print_start.truncated &&
                       print_target_ok(intent->data.print_start.filename,
                                       sizeof(intent->data.print_start.filename))
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_INPUT_SHAPER) {
        char axis = intent->data.shaper.axis;
        return axis == '\0' || axis == 'X' || axis == 'Y' ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_SPOOL_LOAD || intent->kind == PS_INTENT_SPOOL_UNLOAD) {
        return intent->data.spool.spool_id <= PS_INTENT_MAX_SPOOL_ID ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_EXCLUDE_OBJECT) {
        return intent->data.exclude.name[0] != '\0' && object_name_ok(intent->data.exclude.name)
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_SCREEN_LOCK) {
        /* Screen lock is a local UI state; never transmitted to Moonraker. */
        return PS_ERR_UNSUPPORTED;
    }
    if (intent->kind == PS_INTENT_GCODE) {
        const char *text = intent->data.gcode.text;
        size_t index;
        if (intent->data.gcode.truncated || text[0] == '\0') {
            return PS_ERR_INVALID;
        }
        for (index = 0; index < sizeof(intent->data.gcode.text) && text[index] != '\0'; index++) {
            unsigned char character = (unsigned char)text[index];
            if (character < 0x20u || character == 0x7fu) {
                return PS_ERR_INVALID;
            }
        }
        return index < sizeof(intent->data.gcode.text) ? PS_OK : PS_ERR_INVALID;
    }
    return PS_OK;
}

ps_err_t ps_intent_check_new_bounds(const ps_command_intent *intent) {
    switch (intent->kind) {
    case PS_INTENT_SET_ZOFFSET_ABS:
        return isfinite(intent->data.zoffset_abs.offset_mm) &&
                       fabsf(intent->data.zoffset_abs.offset_mm) <= PS_INTENT_MAX_ZOFFSET_MM
                   ? PS_OK
                   : PS_ERR_INVALID;
    case PS_INTENT_TUNE_ALL_HEATERS: {
        uint8_t count = intent->data.tune_all.count;
        uint8_t index;
        if (count < 1u || count > PS_INTENT_MAX_TUNE_JOBS) {
            return PS_ERR_INVALID;
        }
        for (index = 0; index < count; index++) {
            const ps_tune_job *job = &intent->data.tune_all.jobs[index];
            float limit;
            if (job->target == PS_HEATER_BED) {
                limit = PS_INTENT_MAX_BED_C;
            } else if (job->target == PS_HEATER_CHAMBER) {
                limit = PS_INTENT_MAX_CHAMBER_C;
            } else if (job->target == PS_HEATER_TOOLHEAD) {
                limit = PS_INTENT_MAX_TOOLHEAD_C;
            } else {
                return PS_ERR_INVALID;
            }
            if (!isfinite(job->target_c) || job->target_c <= 0.0f || job->target_c > limit) {
                return PS_ERR_INVALID;
            }
        }
        return PS_OK;
    }
    case PS_INTENT_FILE_DELETE:
        return path_prefix_ok(intent->data.file_delete.path, "gcodes/") ? PS_OK : PS_ERR_INVALID;
    case PS_INTENT_FILE_COPY:
        return path_prefix_ok(intent->data.file_copy.source, "usb/") &&
                       path_prefix_ok(intent->data.file_copy.dest, "gcodes/")
                   ? PS_OK
                   : PS_ERR_INVALID;
    case PS_INTENT_SPOOL_WEIGHT: {
        float remaining = intent->data.spool_weight.remaining_g;
        return intent->data.spool_weight.spool_id >= 1u &&
                       intent->data.spool_weight.spool_id <= PS_INTENT_MAX_SPOOL_ID &&
                       isfinite(remaining) && remaining >= 0.0f && remaining <= 100000.0f
                   ? PS_OK
                   : PS_ERR_INVALID;
    }
    default:
        return PS_OK;
    }
}
