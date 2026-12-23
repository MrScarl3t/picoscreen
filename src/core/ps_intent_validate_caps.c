/*
 * Purpose: Checks command intents against printer capabilities and firmware.
 * Ownership: Reads caller-owned intent and capability records.
 * Threading: Pure validation; no I/O or shared mutable state.
 * Lifetime: No allocation; inputs are borrowed during the call.
 * Related: core/ps_intent_validate.c, core/ps_intent_validate_internal.h.
 */
#include "core/ps_intent_validate_internal.h"

static bool caps_have(const ps_capabilities *caps, uint32_t bits) {
    return caps != NULL && (caps->flags & bits) == bits;
}

static bool caps_have_any(const ps_capabilities *caps, uint32_t bits) {
    return caps != NULL && (caps->flags & bits) != 0;
}

ps_err_t ps_intent_check_capabilities(const ps_command_intent *intent,
                                      const ps_capabilities *caps) {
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
    case PS_INTENT_TUNE_LIMIT:
        need = intent->data.tune_limit.kind == PS_TUNE_PRESSURE_ADVANCE ? PS_CAP_EXTRUDER
                                                                        : PS_CAP_TOOLHEAD;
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
        if (intent->data.preheat.tool >= PS_PREHEAT_TOOL_COUNT ||
            (intent->data.preheat.tool != 0 && intent->data.preheat.heat_bed))
            return PS_ERR_INVALID;
        if (!ps_intent_preheat_tool_available(caps, intent->data.preheat.tool))
            return PS_ERR_UNSUPPORTED;
        need = intent->data.preheat.heat_bed ? PS_CAP_HEATER_BED : 0;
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
    case PS_INTENT_QUEUE_CLEAR:
        need = PS_CAP_JOB_QUEUE;
        break;
    case PS_INTENT_INPUT_SHAPER:
        need = PS_CAP_RESONANCE_TESTER;
        break;
    case PS_INTENT_PROBE_CALIBRATE:
        need = PS_CAP_PROBE;
        break;
    case PS_INTENT_SCREWS_TILT_CALCULATE:
        need = PS_CAP_SCREWS_TILT;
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

ps_err_t ps_intent_check_firmware(const ps_command_intent *intent, ps_firmware firmware) {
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
