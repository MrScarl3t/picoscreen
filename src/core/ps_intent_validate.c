/*
 * Purpose: Enforces session, generation, capability, bounds, and confirmation rules.
 * Ownership: Reads caller context; mutates only the caller's ps_intent_gate.
 * Threading: Pure single-call validation; no I/O or shared state.
 * Lifetime: No allocation; pointers are read only during the call.
 * Related: core/ps_intent.h, core/ps_snapshot.h, net/ps_session_cmd.c.
 */
#include "core/ps_intent_validate_internal.h"

#include <math.h>
#include <string.h>

#include "core/ps_snapshot.h"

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
    /* Cold extrude is allowed only after explicit confirmation; all other extruder,
     * speed, delta, and print-state gates still apply. */
    if (snapshot != NULL && !(snapshot->hotend.current_c >= PS_INTENT_MIN_EXTRUDE_C) &&
        !intent->confirmed) {
        return PS_ERR_INVALID;
    }
    return PS_OK;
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
        if (active) {
            return PS_ERR_INVALID;
        }
        return PS_OK;
    case PS_INTENT_SET_ZOFFSET_ABS:
        return PS_OK;
    case PS_INTENT_EXCLUDE_OBJECT:
        return active ? PS_OK : PS_ERR_INVALID;
    case PS_INTENT_QUEUE_ADD:
    case PS_INTENT_QUEUE_CLEAR:
    case PS_INTENT_SCREEN_LOCK:
    case PS_INTENT_UPDATE_REFRESH:
        return PS_OK;
    case PS_INTENT_GCODE:
        return active && strcmp(intent->data.gcode.text, "M105") != 0 ? PS_ERR_INVALID : PS_OK;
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
    error = ps_intent_check_capabilities(intent, context->caps);
    if (error == PS_OK)
        error = ps_intent_check_firmware(intent, context->firmware);
    if (error == PS_OK)
        error = check_motion(intent, context->snapshot);
    if (error == PS_OK)
        error = check_heater(intent);
    if (error == PS_OK)
        error = check_extrude(intent, context->snapshot);
    if (error == PS_OK)
        error = ps_intent_check_levels(intent);
    if (error == PS_OK)
        error = ps_intent_check_new_bounds(intent);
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
