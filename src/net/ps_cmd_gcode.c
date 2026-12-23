/*
 * Purpose: Serializes command intents into G-code scripts.
 * Ownership: Mutates only the caller's script buffer.
 * Threading: Pure; called from the session owner thread.
 * Lifetime: Encoded script lives in the caller's buffer.
 * Related: net/ps_cmd.c, net/ps_cmd_internal.h.
 */
#include "net/ps_cmd_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void ps_cmd_script_format(char *script, size_t capacity, const char *format, ...) {
    va_list args;
    size_t used = strlen(script);
    if (used >= capacity) {
        return;
    }
    va_start(args, format);
    (void)vsnprintf(script + used, capacity - used, format, args);
    va_end(args);
}

static const char *calibration_heater(ps_heater_target target) {
    if (target == PS_HEATER_BED) {
        return "heater_bed";
    }
    if (target == PS_HEATER_CHAMBER) {
        return "chamber";
    }
    return "extruder";
}

static const char *home_axis_suffix(ps_home_axes axes) {
    switch (axes) {
    case PS_HOME_X:
        return " X";
    case PS_HOME_Y:
        return " Y";
    case PS_HOME_Z:
        return " Z";
    case PS_HOME_XY:
        return " X Y";
    case PS_HOME_ALL:
    default:
        return "";
    }
}

ps_err_t ps_cmd_encode_gcode(const ps_command_intent *intent, const ps_capabilities *caps,
                             char *script, size_t capacity) {
    unsigned duty;
    script[0] = '\0';
    switch (intent->kind) {
    case PS_INTENT_HOME:
        ps_cmd_script_format(script, capacity, "G28%s", home_axis_suffix(intent->data.home.axes));
        return PS_OK;
    case PS_INTENT_JOG:
        ps_cmd_script_format(script, capacity,
                             "SAVE_GCODE_STATE NAME=picoscreen\nG91\nG1 %c%.3f F%u\n"
                             "RESTORE_GCODE_STATE NAME=picoscreen",
                             intent->data.jog.axis, (double)intent->data.jog.delta_mm,
                             (unsigned)intent->data.jog.feedrate);
        return PS_OK;
    case PS_INTENT_MOTORS_OFF:
        ps_cmd_script_format(script, capacity, "M84");
        return PS_OK;
    case PS_INTENT_EXTRUDE:
        ps_cmd_script_format(script, capacity,
                             "SAVE_GCODE_STATE NAME=picoscreen\nM83\nG1 E%.3f F%u\n"
                             "RESTORE_GCODE_STATE NAME=picoscreen",
                             (double)intent->data.extrude.delta_mm,
                             (unsigned)(intent->data.extrude.speed_mm_s * 60.0f + 0.5f));
        return PS_OK;
    case PS_INTENT_SET_HEATER:
        if (intent->data.heater.target == PS_HEATER_BED) {
            ps_cmd_script_format(script, capacity, "M140 S%.1f",
                                 (double)intent->data.heater.target_c);
        } else if (intent->data.heater.target == PS_HEATER_CHAMBER) {
            ps_cmd_script_format(script, capacity, "M141 S%.1f",
                                 (double)intent->data.heater.target_c);
        } else {
            ps_cmd_script_format(script, capacity, "M104 S%.1f",
                                 (double)intent->data.heater.target_c);
        }
        return PS_OK;
    case PS_INTENT_PREHEAT: {
        const ps_material_preset *preset = ps_intent_preset(intent->data.preheat.preset);
        uint8_t tool = intent->data.preheat.tool;
        const char *heater = ps_intent_preheat_heater(tool);
        if (!preset || !heater || (tool != 0 && intent->data.preheat.heat_bed))
            return PS_ERR_INVALID;
        ps_cmd_script_format(script, capacity, "SET_HEATER_TEMPERATURE HEATER=%s TARGET=%.1f",
                             heater, (double)preset->toolhead_c);
        if (intent->data.preheat.heat_bed)
            ps_cmd_script_format(script, capacity, "\nM140 S%.1f", (double)preset->bed_c);
        return PS_OK;
    }
    case PS_INTENT_COOLDOWN:
        ps_cmd_script_format(script, capacity, "M104 S0");
        if (caps != NULL && (caps->flags & PS_CAP_HEATER_BED) != 0) {
            ps_cmd_script_format(script, capacity, "\nM140 S0");
        }
        if (caps != NULL && (caps->flags & PS_CAP_CHAMBER) != 0) {
            ps_cmd_script_format(script, capacity, "\nM141 S0");
        }
        return PS_OK;
    case PS_INTENT_SET_FAN:
        duty = ((unsigned)intent->data.level.percent * 255u + 50u) / 100u;
        ps_cmd_script_format(script, capacity, "M106 P%u S%u", (unsigned)intent->data.level.index,
                             duty);
        return PS_OK;
    case PS_INTENT_SET_LIGHT:
        ps_cmd_script_format(script, capacity, "SET_LED LED=light%u WHITE=%.2f",
                             (unsigned)intent->data.level.index,
                             (double)intent->data.level.percent / 100.0);
        return PS_OK;
    case PS_INTENT_TUNE_LIMIT: {
        const double value = intent->data.tune_limit.value;
        switch (intent->data.tune_limit.kind) {
        case PS_TUNE_PRESSURE_ADVANCE:
            ps_cmd_script_format(script, capacity, "SET_PRESSURE_ADVANCE ADVANCE=%.2f", value);
            return PS_OK;
        case PS_TUNE_ACCELERATION:
            ps_cmd_script_format(script, capacity, "SET_VELOCITY_LIMIT ACCEL=%.0f", value);
            return PS_OK;
        case PS_TUNE_VELOCITY:
            ps_cmd_script_format(script, capacity, "SET_VELOCITY_LIMIT VELOCITY=%.1f", value);
            return PS_OK;
        default:
            return PS_ERR_INVALID;
        }
    }
    case PS_INTENT_TUNE_SPEED:
        ps_cmd_script_format(script, capacity, "M220 S%u", (unsigned)intent->data.tune.percent);
        return PS_OK;
    case PS_INTENT_TUNE_FLOW:
        ps_cmd_script_format(script, capacity, "M221 S%u", (unsigned)intent->data.tune.percent);
        return PS_OK;
    case PS_INTENT_TUNE_ZOFFSET:
        ps_cmd_script_format(script, capacity, "SET_GCODE_OFFSET Z_ADJUST=%.3f MOVE=1",
                             (double)intent->data.zoffset.delta_mm);
        return PS_OK;
    case PS_INTENT_SET_ZOFFSET_ABS:
        ps_cmd_script_format(script, capacity, "SET_GCODE_OFFSET Z=%.3f",
                             (double)intent->data.zoffset_abs.offset_mm);
        return PS_OK;
    case PS_INTENT_SCREWS_TILT_CALCULATE:
        ps_cmd_script_format(script, capacity, "SCREWS_TILT_CALCULATE");
        return PS_OK;
    case PS_INTENT_TUNE_ALL_HEATERS: {
        uint8_t index;
        uint8_t count = intent->data.tune_all.count;
        if (count > PS_INTENT_MAX_TUNE_JOBS) {
            count = PS_INTENT_MAX_TUNE_JOBS;
        }
        for (index = 0; index < count; index++) {
            const ps_tune_job *job = &intent->data.tune_all.jobs[index];
            if (index > 0) {
                ps_cmd_script_format(script, capacity, "\n");
            }
            ps_cmd_script_format(script, capacity, "%s HEATER=%s TARGET=%.1f",
                                 job->mpc ? "MPC_CALIBRATE" : "PID_CALIBRATE",
                                 calibration_heater(job->target), (double)job->target_c);
        }
        return PS_OK;
    }
    case PS_INTENT_ESTOP:
        if (intent->data.estop.mode == PS_ESTOP_SAFE) {
            ps_cmd_script_format(script, capacity, "M112");
            return PS_OK;
        }
        return PS_ERR_INVALID;
    case PS_INTENT_SET_SPOOL:
        ps_cmd_script_format(script, capacity, "SET_ACTIVE_SPOOL SPOOL_ID=%u",
                             (unsigned)intent->data.set_spool.spool_id);
        return PS_OK;
    case PS_INTENT_SELECT_TOOL:
        ps_cmd_script_format(script, capacity, "T%u", (unsigned)intent->data.select_tool.tool);
        return PS_OK;
    case PS_INTENT_BED_MESH_CALIBRATE:
        ps_cmd_script_format(script, capacity, "BED_MESH_CALIBRATE");
        return PS_OK;
    case PS_INTENT_PID_CALIBRATE:
    case PS_INTENT_MPC_CALIBRATE: {
        const char *heater = calibration_heater(intent->data.calibrate.target);
        ps_cmd_script_format(script, capacity, "%s HEATER=%s TARGET=%.1f",
                             intent->kind == PS_INTENT_MPC_CALIBRATE ? "MPC_CALIBRATE"
                                                                     : "PID_CALIBRATE",
                             heater, (double)intent->data.calibrate.target_c);
        return PS_OK;
    }
    case PS_INTENT_SAVE_CONFIG:
        ps_cmd_script_format(script, capacity, "SAVE_CONFIG");
        return PS_OK;
    case PS_INTENT_POWER_TOGGLE:
        ps_cmd_script_format(script, capacity, "SET_PIN PIN=%s VALUE=%u", intent->data.power.device,
                             intent->data.power.on ? 1u : 0u);
        return PS_OK;
    case PS_INTENT_INPUT_SHAPER:
        if (intent->data.shaper.axis == '\0') {
            ps_cmd_script_format(script, capacity, "SHAPER_CALIBRATE");
        } else {
            ps_cmd_script_format(script, capacity, "SHAPER_CALIBRATE AXIS=%c",
                                 intent->data.shaper.axis);
        }
        return PS_OK;
    case PS_INTENT_PROBE_CALIBRATE:
        ps_cmd_script_format(script, capacity, "PROBE_CALIBRATE");
        return PS_OK;
    case PS_INTENT_FIRMWARE_RESTART:
        ps_cmd_script_format(script, capacity, "FIRMWARE_RESTART");
        return PS_OK;
    case PS_INTENT_SPOOL_LOAD:
        if (intent->data.spool.spool_id != 0) {
            ps_cmd_script_format(script, capacity, "SET_ACTIVE_SPOOL SPOOL_ID=%u\nLOAD_FILAMENT",
                                 (unsigned)intent->data.spool.spool_id);
        } else {
            ps_cmd_script_format(script, capacity, "LOAD_FILAMENT");
        }
        return PS_OK;
    case PS_INTENT_SPOOL_UNLOAD:
        ps_cmd_script_format(script, capacity, "UNLOAD_FILAMENT");
        return PS_OK;
    case PS_INTENT_EXCLUDE_OBJECT:
        ps_cmd_script_format(script, capacity, "EXCLUDE_OBJECT NAME=\"%s\"",
                             intent->data.exclude.name);
        return PS_OK;
    case PS_INTENT_GCODE:
        ps_cmd_script_format(script, capacity, "%s", intent->data.gcode.text);
        return PS_OK;
    case PS_INTENT_SCREEN_LOCK:
        /* Local UI state; this intent must never reach the transport. */
        return PS_ERR_UNSUPPORTED;
    default:
        return PS_ERR_INVALID;
    }
}
