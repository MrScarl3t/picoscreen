/*
 * Purpose: Enforces session, generation, capability, bounds, and confirmation rules.
 * Ownership: Reads caller context; mutates only the caller's ps_intent_gate.
 * Threading: Pure single-call validation; no I/O or shared state.
 * Lifetime: No allocation; pointers are read only during the call.
 * Related: core/ps_intent.h, core/ps_snapshot.h, net/ps_session_cmd.c.
 */
#include "core/ps_intent.h"

#include <math.h>
#include <string.h>

#include "core/ps_snapshot.h"

static bool caps_have(const ps_capabilities *caps, uint32_t bits) {
    return caps != NULL && (caps->flags & bits) == bits;
}

static bool caps_have_any(const ps_capabilities *caps, uint32_t bits) {
    return caps != NULL && (caps->flags & bits) != 0;
}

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

static bool filename_ok(const char *name) {
    size_t index;
    if (name == NULL) {
        return false;
    }
    for (index = 0; index < PS_FILENAME_MAX; index++) {
        unsigned char character = (unsigned char)name[index];
        if (character == '\0') {
            break;
        }
        if (character < 0x20u || character == 0x7fu || character == '/' || character == '\\' ||
            character == '"' || character == '\'') {
            return false;
        }
    }
    if (index == 0 || index >= PS_FILENAME_MAX) {
        return false;
    }
    return strstr(name, "..") == NULL;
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
    for (length = 0; path[length] != '\0'; length++) {
        unsigned char character = (unsigned char)path[length];
        if (length >= PS_INTENT_PATH_MAX || character < 0x20u || character == 0x7fu ||
            character == '\\' || character == '"') {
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

static ps_err_t check_capabilities(const ps_command_intent *intent, const ps_capabilities *caps) {
    uint32_t need = 0;
    uint32_t need_any = 0;
    ps_heater_target target = PS_HEATER_TOOLHEAD;
    switch (intent->kind) {
    case PS_INTENT_HOME:
    case PS_INTENT_JOG:
    case PS_INTENT_MOTORS_OFF:
    case PS_INTENT_TUNE_SPEED:
    case PS_INTENT_TUNE_FLOW:
    case PS_INTENT_TUNE_ZOFFSET:
    case PS_INTENT_SET_ZOFFSET_ABS:
        need = PS_CAP_GCODE_MOVE;
        break;
    case PS_INTENT_EXTRUDE:
        need = PS_CAP_GCODE_MOVE | PS_CAP_EXTRUDER;
        break;
    case PS_INTENT_SET_HEATER:
        target = intent->data.heater.target;
        if (target == PS_HEATER_BED) {
            need = PS_CAP_HEATER_BED;
        } else if (target == PS_HEATER_CHAMBER) {
            need = PS_CAP_CHAMBER;
        } else {
            need = PS_CAP_EXTRUDER;
        }
        break;
    case PS_INTENT_PID_CALIBRATE:
    case PS_INTENT_MPC_CALIBRATE:
        target = intent->data.calibrate.target;
        if (target == PS_HEATER_BED) {
            need = PS_CAP_HEATER_BED;
        } else if (target == PS_HEATER_CHAMBER) {
            need = PS_CAP_CHAMBER;
        } else {
            need = PS_CAP_EXTRUDER;
        }
        if (intent->kind == PS_INTENT_MPC_CALIBRATE) {
            need |= PS_CAP_MPC;
        }
        break;
    case PS_INTENT_PREHEAT:
        need = PS_CAP_EXTRUDER | PS_CAP_HEATER_BED;
        break;
    case PS_INTENT_COOLDOWN:
        need = PS_CAP_EXTRUDER;
        break;
    case PS_INTENT_SET_FAN:
        need = PS_CAP_FAN;
        break;
    case PS_INTENT_SET_LIGHT:
        need = PS_CAP_LIGHT;
        break;
    case PS_INTENT_PRINT_START:
        need = PS_CAP_VIRTUAL_SDCARD;
        if (intent->data.print_start.level) {
            need |= PS_CAP_GCODE_MOVE;
        }
        if (intent->data.print_start.bed_mesh) {
            need |= PS_CAP_BED_MESH;
        }
        if (intent->data.print_start.purge) {
            need |= PS_CAP_PURGE_LINE;
        }
        break;
    case PS_INTENT_PRINT_PAUSE:
    case PS_INTENT_PRINT_RESUME:
    case PS_INTENT_PRINT_CANCEL:
        need = PS_CAP_VIRTUAL_SDCARD;
        break;
    case PS_INTENT_SET_SPOOL:
        need = PS_CAP_SPOOLMAN;
        break;
    case PS_INTENT_SELECT_TOOL:
        need_any = PS_CAP_MMU | PS_CAP_AFC;
        break;
    case PS_INTENT_BED_MESH_CALIBRATE:
        need = PS_CAP_BED_MESH;
        break;
    case PS_INTENT_POWER_TOGGLE:
        need = PS_CAP_POWER;
        break;
    case PS_INTENT_UPDATE_COMPONENT:
    case PS_INTENT_UPDATE_ALL:
    case PS_INTENT_UPDATE_REFRESH:
        need = PS_CAP_UPDATE;
        break;
    case PS_INTENT_QUEUE_ADD:
        need = PS_CAP_JOB_QUEUE;
        break;
    case PS_INTENT_INPUT_SHAPER:
        need = PS_CAP_INPUT_SHAPER;
        break;
    case PS_INTENT_PROBE_CALIBRATE:
    case PS_INTENT_SCREWS_TILT_CALCULATE:
        need = PS_CAP_PROBE;
        break;
    case PS_INTENT_TUNE_ALL_HEATERS: {
        uint8_t index;
        uint8_t count = intent->data.tune_all.count;
        if (count > PS_INTENT_MAX_TUNE_JOBS) {
            count = PS_INTENT_MAX_TUNE_JOBS;
        }
        for (index = 0; index < count; index++) {
            const ps_tune_job *job = &intent->data.tune_all.jobs[index];
            if (job->target == PS_HEATER_BED) {
                need |= PS_CAP_HEATER_BED;
            } else if (job->target == PS_HEATER_CHAMBER) {
                need |= PS_CAP_CHAMBER;
            } else if (job->target == PS_HEATER_TOOLHEAD) {
                need |= PS_CAP_EXTRUDER;
            } else {
                return PS_ERR_INVALID;
            }
            if (job->mpc) {
                need |= PS_CAP_MPC;
            }
        }
        break;
    }
    case PS_INTENT_SPOOL_WEIGHT:
        need = PS_CAP_SPOOLMAN;
        break;
    case PS_INTENT_SPOOL_LOAD:
    case PS_INTENT_SPOOL_UNLOAD:
        need = PS_CAP_FILAMENT_MACROS;
        if (intent->data.spool.spool_id != 0) {
            need |= PS_CAP_SPOOLMAN;
        }
        break;
    case PS_INTENT_EXCLUDE_OBJECT:
        need = PS_CAP_EXCLUDE_OBJECT;
        break;
    case PS_INTENT_FILE_DELETE:
    case PS_INTENT_FILE_COPY:
    case PS_INTENT_SAVE_CONFIG:
    case PS_INTENT_ESTOP:
    case PS_INTENT_FIRMWARE_RESTART:
    case PS_INTENT_HOST_REBOOT:
    case PS_INTENT_HOST_SHUTDOWN:
    case PS_INTENT_SCREEN_LOCK:
    case PS_INTENT_NONE:
    default:
        need = 0;
        break;
    }
    if (need != 0 && !caps_have(caps, need)) {
        return PS_ERR_UNSUPPORTED;
    }
    if (need_any != 0 && !caps_have_any(caps, need_any)) {
        return PS_ERR_UNSUPPORTED;
    }
    return PS_OK;
}

static ps_err_t check_firmware(const ps_command_intent *intent, ps_firmware firmware) {
    if (intent->kind == PS_INTENT_MPC_CALIBRATE && firmware != PS_FIRMWARE_KALICO) {
        return PS_ERR_UNSUPPORTED;
    }
    if (intent->kind == PS_INTENT_SCREWS_TILT_CALCULATE && firmware != PS_FIRMWARE_KLIPPER &&
        firmware != PS_FIRMWARE_KALICO) {
        return PS_ERR_UNSUPPORTED;
    }
    if (intent->kind == PS_INTENT_TUNE_ALL_HEATERS) {
        uint8_t index;
        uint8_t count = intent->data.tune_all.count;
        if (count > PS_INTENT_MAX_TUNE_JOBS) {
            count = PS_INTENT_MAX_TUNE_JOBS;
        }
        for (index = 0; index < count; index++) {
            if (intent->data.tune_all.jobs[index].mpc && firmware != PS_FIRMWARE_KALICO) {
                return PS_ERR_UNSUPPORTED;
            }
        }
    }
    return PS_OK;
}

static ps_err_t check_motion(const ps_command_intent *intent, const ps_snapshot *snapshot) {
    uint8_t needed;
    if (intent->kind == PS_INTENT_HOME) {
        return intent->data.home.axes <= PS_HOME_XY ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind != PS_INTENT_JOG) {
        return PS_OK;
    }
    if (!isfinite(intent->data.jog.delta_mm) || intent->data.jog.delta_mm == 0.0f ||
        fabsf(intent->data.jog.delta_mm) > PS_INTENT_MAX_JOG_MM) {
        return PS_ERR_INVALID;
    }
    if (intent->data.jog.feedrate < PS_INTENT_MIN_FEEDRATE ||
        intent->data.jog.feedrate > PS_INTENT_MAX_FEEDRATE) {
        return PS_ERR_INVALID;
    }
    switch (intent->data.jog.axis) {
    case 'X':
        needed = 0x01u;
        break;
    case 'Y':
        needed = 0x02u;
        break;
    case 'Z':
        needed = 0x04u;
        break;
    default:
        return PS_ERR_INVALID;
    }
    return snapshot != NULL && (snapshot->homed_axes & needed) == needed ? PS_OK : PS_ERR_INVALID;
}

static ps_err_t check_heater(const ps_command_intent *intent) {
    float limit;
    float target;
    if (intent->kind == PS_INTENT_PREHEAT) {
        return ps_intent_preset(intent->data.preheat.preset) != NULL ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind != PS_INTENT_SET_HEATER) {
        return PS_OK;
    }
    target = intent->data.heater.target_c;
    if (!isfinite(target) || target < 0.0f) {
        return PS_ERR_INVALID;
    }
    if (intent->data.heater.target == PS_HEATER_BED) {
        limit = PS_INTENT_MAX_BED_C;
    } else if (intent->data.heater.target == PS_HEATER_CHAMBER) {
        limit = PS_INTENT_MAX_CHAMBER_C;
    } else if (intent->data.heater.target == PS_HEATER_TOOLHEAD) {
        limit = PS_INTENT_MAX_TOOLHEAD_C;
    } else {
        return PS_ERR_INVALID;
    }
    return target <= limit ? PS_OK : PS_ERR_INVALID;
}

static ps_err_t check_extrude(const ps_command_intent *intent, const ps_snapshot *snapshot) {
    if (intent->kind != PS_INTENT_EXTRUDE) {
        return PS_OK;
    }
    if (intent->data.extrude.extruder != 0) {
        return PS_ERR_UNSUPPORTED;
    }
    if (!isfinite(intent->data.extrude.delta_mm) || intent->data.extrude.delta_mm == 0.0f ||
        fabsf(intent->data.extrude.delta_mm) > PS_INTENT_MAX_EXTRUDE_MM) {
        return PS_ERR_INVALID;
    }
    if (!isfinite(intent->data.extrude.speed_mm_s) ||
        intent->data.extrude.speed_mm_s < PS_INTENT_MIN_EXTRUDE_SPEED ||
        intent->data.extrude.speed_mm_s > PS_INTENT_MAX_EXTRUDE_SPEED) {
        return PS_ERR_INVALID;
    }
    if (snapshot != NULL && intent->data.extrude.delta_mm > 0.0f &&
        snapshot->hotend.current_c < PS_INTENT_MIN_EXTRUDE_C) {
        return PS_ERR_INVALID;
    }
    return PS_OK;
}

static ps_err_t check_levels(const ps_command_intent *intent) {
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
        return !intent->data.print_start.truncated && filename_ok(intent->data.print_start.filename)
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
            limit = 80.0f;
        } else {
            return PS_ERR_INVALID;
        }
        return isfinite(target) && target > 0.0f && target <= limit ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_POWER_TOGGLE) {
        return filename_ok(intent->data.power.device) ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_UPDATE_COMPONENT) {
        return filename_ok(intent->data.update.name) ? PS_OK : PS_ERR_INVALID;
    }
    if (intent->kind == PS_INTENT_QUEUE_ADD) {
        return !intent->data.print_start.truncated && filename_ok(intent->data.print_start.filename)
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
        return intent->data.exclude.name[0] != '\0' &&
                       strlen(intent->data.exclude.name) < sizeof(intent->data.exclude.name) - 1 &&
                       object_name_ok(intent->data.exclude.name)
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
        for (index = 0; text[index] != '\0'; index++) {
            unsigned char character = (unsigned char)text[index];
            if (character < 0x20u || character == 0x7fu) {
                return PS_ERR_INVALID;
            }
        }
        return index < sizeof(intent->data.gcode.text) ? PS_OK : PS_ERR_INVALID;
    }
    return PS_OK;
}

static ps_err_t check_new_bounds(const ps_command_intent *intent) {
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
                limit = 80.0f;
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

static ps_err_t check_print_state(const ps_command_intent *intent, const ps_snapshot *snapshot) {
    bool active;
    if (snapshot == NULL) {
        return intent->kind == PS_INTENT_ESTOP ? PS_OK : PS_ERR_STALE;
    }
    active = ps_print_state_is_active(snapshot->state);
    switch (intent->kind) {
    case PS_INTENT_PRINT_START:
        return active ? PS_ERR_INVALID : PS_OK;
    case PS_INTENT_PRINT_PAUSE:
        return snapshot->state == PS_PRINT_PRINTING ? PS_OK : PS_ERR_INVALID;
    case PS_INTENT_PRINT_RESUME:
        return snapshot->state == PS_PRINT_PAUSED ? PS_OK : PS_ERR_INVALID;
    case PS_INTENT_PRINT_CANCEL:
        return active ? PS_OK : PS_ERR_INVALID;
    case PS_INTENT_TUNE_SPEED:
    case PS_INTENT_TUNE_FLOW:
    case PS_INTENT_TUNE_ZOFFSET:
        return active ? PS_OK : PS_ERR_INVALID;
    case PS_INTENT_HOME:
    case PS_INTENT_JOG:
    case PS_INTENT_EXTRUDE:
        return snapshot->state == PS_PRINT_PRINTING ? PS_ERR_INVALID : PS_OK;
    case PS_INTENT_SET_SPOOL:
    case PS_INTENT_SELECT_TOOL:
    case PS_INTENT_BED_MESH_CALIBRATE:
    case PS_INTENT_PID_CALIBRATE:
    case PS_INTENT_MPC_CALIBRATE:
    case PS_INTENT_SAVE_CONFIG:
    case PS_INTENT_UPDATE_COMPONENT:
    case PS_INTENT_UPDATE_ALL:
    case PS_INTENT_INPUT_SHAPER:
    case PS_INTENT_PROBE_CALIBRATE:
    case PS_INTENT_SCREWS_TILT_CALCULATE:
    case PS_INTENT_TUNE_ALL_HEATERS:
    case PS_INTENT_FIRMWARE_RESTART:
    case PS_INTENT_HOST_REBOOT:
    case PS_INTENT_HOST_SHUTDOWN:
    case PS_INTENT_SPOOL_LOAD:
    case PS_INTENT_SPOOL_UNLOAD:
        return active ? PS_ERR_INVALID : PS_OK;
    case PS_INTENT_FILE_DELETE:
        return snapshot->state == PS_PRINT_STANDBY || snapshot->state == PS_PRINT_COMPLETE ||
                       snapshot->state == PS_PRINT_ERROR || snapshot->state == PS_PRINT_CANCELLED
                   ? PS_OK
                   : PS_ERR_INVALID;
    case PS_INTENT_FILE_COPY:
    case PS_INTENT_SET_ZOFFSET_ABS:
        return PS_OK;
    case PS_INTENT_EXCLUDE_OBJECT:
        return active ? PS_OK : PS_ERR_INVALID;
    case PS_INTENT_QUEUE_ADD:
    case PS_INTENT_SCREEN_LOCK:
    case PS_INTENT_GCODE:
    case PS_INTENT_UPDATE_REFRESH:
        return PS_OK;
    case PS_INTENT_POWER_TOGGLE:
        return active && !intent->data.power.safe ? PS_ERR_INVALID : PS_OK;
    case PS_INTENT_ESTOP:
        return PS_OK;
    default:
        return PS_OK;
    }
}

static ps_err_t check_generation(const ps_command_intent *intent, const ps_intent_gate *gate) {
    if (intent->snapshot_gen == 0) {
        return PS_ERR_INVALID;
    }
    if (gate->session_gen == 0) {
        return intent->kind == PS_INTENT_ESTOP ? PS_OK : PS_ERR_STALE;
    }
    if (intent->snapshot_gen != gate->session_gen) {
        return PS_ERR_STALE;
    }
    return gate->accepted_gen != 0 && intent->snapshot_gen < gate->accepted_gen ? PS_ERR_STALE
                                                                                : PS_OK;
}

ps_err_t ps_intent_validate(const ps_command_intent *intent, const ps_intent_context *context,
                            ps_intent_gate *gate) {
    ps_err_t error;
    bool emergency;
    if (intent == NULL || context == NULL || gate == NULL || intent->kind <= PS_INTENT_NONE ||
        intent->kind >= PS_INTENT__COUNT) {
        return PS_ERR_INVALID;
    }
    if (context->session == PS_INTENT_OFFLINE) {
        return PS_ERR_IO;
    }
    if (context->session != PS_INTENT_CONTROL) {
        return PS_ERR_READ_ONLY;
    }
    emergency = intent->kind == PS_INTENT_ESTOP;
    if (!emergency) {
        if (context->snapshot == NULL) {
            return PS_ERR_STALE;
        }
        if (context->now_ms >= 0 && !ps_snapshot_is_fresh(context->snapshot, context->now_ms)) {
            return PS_ERR_STALE;
        }
    }
    error = check_generation(intent, gate);
    if (error != PS_OK) {
        return error;
    }
    if (emergency) {
        if (intent->data.estop.mode > PS_ESTOP_HARD) {
            return PS_ERR_INVALID;
        }
        return intent->confirmed || intent->data.estop.mode != PS_ESTOP_PROMPT
                   ? PS_OK
                   : PS_ERR_CONFIRM_REQUIRED;
    }
    error = check_capabilities(intent, context->caps);
    if (error == PS_OK)
        error = check_firmware(intent, context->firmware);
    if (error == PS_OK)
        error = check_motion(intent, context->snapshot);
    if (error == PS_OK)
        error = check_heater(intent);
    if (error == PS_OK)
        error = check_extrude(intent, context->snapshot);
    if (error == PS_OK)
        error = check_levels(intent);
    if (error == PS_OK)
        error = check_new_bounds(intent);
    if (error == PS_OK)
        error = check_print_state(intent, context->snapshot);
    if (error != PS_OK) {
        return error;
    }
    if (!intent->confirmed && ps_intent_needs_confirm(intent, context->snapshot->state)) {
        return PS_ERR_CONFIRM_REQUIRED;
    }
    if (gate->session_gen != 0) {
        gate->accepted_gen = intent->snapshot_gen;
    }
    return PS_OK;
}
