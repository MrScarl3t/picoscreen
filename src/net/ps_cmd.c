/*
 * Purpose: Serializes command intents into strict JSON-RPC parameter objects.
 * Ownership: Mutates only caller-provided buffers; no persistent state.
 * Threading: Pure; called from the single session owner thread.
 * Lifetime: Encoded text lives in the caller's params buffer.
 * Related: net/ps_cmd.h, net/ps_session_cmd.c.
 */
#include "net/ps_cmd.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct cmd_writer {
    char *buffer;
    size_t capacity;
    size_t used;
    bool ok;
} cmd_writer;

static void writer_text(cmd_writer *out, const char *text) {
    size_t length;
    if (!out->ok) {
        return;
    }
    length = strlen(text);
    if (out->used + length >= out->capacity) {
        out->ok = false;
        return;
    }
    memcpy(out->buffer + out->used, text, length);
    out->used += length;
    out->buffer[out->used] = '\0';
}

static void writer_format(cmd_writer *out, const char *format, ...) {
    va_list args;
    int written;
    if (!out->ok) {
        return;
    }
    va_start(args, format);
    written = vsnprintf(out->buffer + out->used, out->capacity - out->used, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= out->capacity - out->used) {
        out->ok = false;
        return;
    }
    out->used += (size_t)written;
}

static void writer_json_string(cmd_writer *out, const char *text) {
    writer_text(out, "\"");
    while (*text != '\0' && out->ok) {
        unsigned char character = (unsigned char)*text++;
        if (character == '"' || character == '\\') {
            writer_format(out, "\\%c", character);
        } else if (character == '\n') {
            writer_text(out, "\\n");
        } else if (character == '\r') {
            writer_text(out, "\\r");
        } else if (character == '\t') {
            writer_text(out, "\\t");
        } else if (character < 0x20u) {
            writer_format(out, "\\u%04x", (unsigned)character);
        } else {
            writer_format(out, "%c", character);
        }
    }
    writer_text(out, "\"");
}

static void script_format(char *script, size_t capacity, const char *format, ...) {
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

static ps_err_t encode_gcode(const ps_command_intent *intent, const ps_capabilities *caps,
                             char *script, size_t capacity) {
    unsigned duty;
    const ps_material_preset *preset;
    script[0] = '\0';
    switch (intent->kind) {
    case PS_INTENT_HOME:
        script_format(script, capacity, "G28%s", home_axis_suffix(intent->data.home.axes));
        return PS_OK;
    case PS_INTENT_JOG:
        script_format(script, capacity,
                      "SAVE_GCODE_STATE NAME=picoscreen\nG91\nG1 %c%.3f F%u\n"
                      "RESTORE_GCODE_STATE NAME=picoscreen",
                      intent->data.jog.axis, (double)intent->data.jog.delta_mm,
                      (unsigned)intent->data.jog.feedrate);
        return PS_OK;
    case PS_INTENT_MOTORS_OFF:
        script_format(script, capacity, "M84");
        return PS_OK;
    case PS_INTENT_EXTRUDE:
        script_format(script, capacity,
                      "SAVE_GCODE_STATE NAME=picoscreen\nM83\nG1 E%.3f F%u\n"
                      "RESTORE_GCODE_STATE NAME=picoscreen",
                      (double)intent->data.extrude.delta_mm,
                      (unsigned)(intent->data.extrude.speed_mm_s * 60.0f + 0.5f));
        return PS_OK;
    case PS_INTENT_SET_HEATER:
        if (intent->data.heater.target == PS_HEATER_BED) {
            script_format(script, capacity, "M140 S%.1f", (double)intent->data.heater.target_c);
        } else if (intent->data.heater.target == PS_HEATER_CHAMBER) {
            script_format(script, capacity, "M141 S%.1f", (double)intent->data.heater.target_c);
        } else {
            script_format(script, capacity, "M104 S%.1f", (double)intent->data.heater.target_c);
        }
        return PS_OK;
    case PS_INTENT_PREHEAT:
        preset = ps_intent_preset(intent->data.preheat.preset);
        if (preset == NULL) {
            return PS_ERR_INVALID;
        }
        script_format(script, capacity, "M104 S%.1f\nM140 S%.1f", (double)preset->toolhead_c,
                      (double)preset->bed_c);
        return PS_OK;
    case PS_INTENT_COOLDOWN:
        script_format(script, capacity, "M104 S0");
        if (caps != NULL && (caps->flags & PS_CAP_HEATER_BED) != 0) {
            script_format(script, capacity, "\nM140 S0");
        }
        if (caps != NULL && (caps->flags & PS_CAP_CHAMBER) != 0) {
            script_format(script, capacity, "\nM141 S0");
        }
        return PS_OK;
    case PS_INTENT_SET_FAN:
        duty = ((unsigned)intent->data.level.percent * 255u + 50u) / 100u;
        script_format(script, capacity, "M106 P%u S%u", (unsigned)intent->data.level.index, duty);
        return PS_OK;
    case PS_INTENT_SET_LIGHT:
        script_format(script, capacity, "SET_LED LED=light%u WHITE=%.2f",
                      (unsigned)intent->data.level.index,
                      (double)intent->data.level.percent / 100.0);
        return PS_OK;
    case PS_INTENT_TUNE_SPEED:
        script_format(script, capacity, "M220 S%u", (unsigned)intent->data.tune.percent);
        return PS_OK;
    case PS_INTENT_TUNE_FLOW:
        script_format(script, capacity, "M221 S%u", (unsigned)intent->data.tune.percent);
        return PS_OK;
    case PS_INTENT_TUNE_ZOFFSET:
        script_format(script, capacity, "SET_GCODE_OFFSET Z_ADJUST=%.3f MOVE=1",
                      (double)intent->data.zoffset.delta_mm);
        return PS_OK;
    case PS_INTENT_SET_ZOFFSET_ABS:
        script_format(script, capacity, "SET_GCODE_OFFSET Z=%.3f",
                      (double)intent->data.zoffset_abs.offset_mm);
        return PS_OK;
    case PS_INTENT_SCREWS_TILT_CALCULATE:
        script_format(script, capacity, "SCREWS_TILT_CALCULATE");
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
                script_format(script, capacity, "\n");
            }
            script_format(script, capacity, "%s HEATER=%s TARGET=%.1f",
                          job->mpc ? "MPC_CALIBRATE" : "PID_CALIBRATE",
                          calibration_heater(job->target), (double)job->target_c);
        }
        return PS_OK;
    }
    case PS_INTENT_ESTOP:
        if (intent->data.estop.mode == PS_ESTOP_SAFE) {
            script_format(script, capacity, "M112");
            return PS_OK;
        }
        return PS_ERR_INVALID;
    case PS_INTENT_SET_SPOOL:
        script_format(script, capacity, "SET_ACTIVE_SPOOL SPOOL_ID=%u",
                      (unsigned)intent->data.set_spool.spool_id);
        return PS_OK;
    case PS_INTENT_SELECT_TOOL:
        script_format(script, capacity, "T%u", (unsigned)intent->data.select_tool.tool);
        return PS_OK;
    case PS_INTENT_BED_MESH_CALIBRATE:
        script_format(script, capacity, "BED_MESH_CALIBRATE");
        return PS_OK;
    case PS_INTENT_PID_CALIBRATE:
    case PS_INTENT_MPC_CALIBRATE: {
        const char *heater = calibration_heater(intent->data.calibrate.target);
        script_format(script, capacity, "%s HEATER=%s TARGET=%.1f",
                      intent->kind == PS_INTENT_MPC_CALIBRATE ? "MPC_CALIBRATE" : "PID_CALIBRATE",
                      heater, (double)intent->data.calibrate.target_c);
        return PS_OK;
    }
    case PS_INTENT_SAVE_CONFIG:
        script_format(script, capacity, "SAVE_CONFIG");
        return PS_OK;
    case PS_INTENT_POWER_TOGGLE:
        script_format(script, capacity, "SET_PIN PIN=%s VALUE=%u", intent->data.power.device,
                      intent->data.power.on ? 1u : 0u);
        return PS_OK;
    case PS_INTENT_INPUT_SHAPER:
        if (intent->data.shaper.axis == '\0') {
            script_format(script, capacity, "SHAPER_CALIBRATE");
        } else {
            script_format(script, capacity, "SHAPER_CALIBRATE AXIS=%c", intent->data.shaper.axis);
        }
        return PS_OK;
    case PS_INTENT_PROBE_CALIBRATE:
        script_format(script, capacity, "PROBE_CALIBRATE");
        return PS_OK;
    case PS_INTENT_FIRMWARE_RESTART:
        script_format(script, capacity, "FIRMWARE_RESTART");
        return PS_OK;
    case PS_INTENT_SPOOL_LOAD:
        if (intent->data.spool.spool_id != 0) {
            script_format(script, capacity, "SET_ACTIVE_SPOOL SPOOL_ID=%u\nLOAD_FILAMENT",
                          (unsigned)intent->data.spool.spool_id);
        } else {
            script_format(script, capacity, "LOAD_FILAMENT");
        }
        return PS_OK;
    case PS_INTENT_SPOOL_UNLOAD:
        script_format(script, capacity, "UNLOAD_FILAMENT");
        return PS_OK;
    case PS_INTENT_EXCLUDE_OBJECT:
        script_format(script, capacity, "EXCLUDE_OBJECT NAME=\"%s\"", intent->data.exclude.name);
        return PS_OK;
    case PS_INTENT_GCODE:
        script_format(script, capacity, "%s", intent->data.gcode.text);
        return PS_OK;
    case PS_INTENT_SCREEN_LOCK:
        /* Local UI state; this intent must never reach the transport. */
        return PS_ERR_UNSUPPORTED;
    default:
        return PS_ERR_INVALID;
    }
}

const char *ps_cmd_method_name(ps_cmd_method method) {
    switch (method) {
    case PS_CMD_PRINT_START:
        return "printer.print.start";
    case PS_CMD_PRINT_PAUSE:
        return "printer.print.pause";
    case PS_CMD_PRINT_RESUME:
        return "printer.print.resume";
    case PS_CMD_PRINT_CANCEL:
        return "printer.print.cancel";
    case PS_CMD_EMERGENCY_STOP:
        return "printer.emergency_stop";
    case PS_CMD_UPDATE_CLIENT:
        return "machine.update.client";
    case PS_CMD_DEVICE_POWER:
        return "machine.device_power.device";
    case PS_CMD_QUEUE_ADD:
        return "server.job_queue.post_job";
    case PS_CMD_MACHINE_REBOOT:
        return "machine.reboot";
    case PS_CMD_MACHINE_SHUTDOWN:
        return "machine.shutdown";
    case PS_CMD_FILES_DELETE:
        return "server.files.delete_file";
    case PS_CMD_FILES_COPY:
        return "server.files.copy";
    case PS_CMD_SPOOLMAN_PROXY:
        return "server.spoolman.proxy";
    case PS_CMD_UPDATE_ALL:
        return "machine.update.all";
    case PS_CMD_UPDATE_REFRESH:
        return "machine.update.refresh";
    case PS_CMD_GCODE_SCRIPT:
    default:
        return "printer.gcode.script";
    }
}

ps_err_t ps_cmd_encode(const ps_command_intent *intent, const ps_capabilities *caps,
                       ps_cmd_method *method, char *params, size_t capacity, size_t *length) {
    cmd_writer out;
    char script[PS_CMD_SCRIPT_MAX];
    ps_err_t error = PS_OK;
    if (intent == NULL || method == NULL || params == NULL || capacity == 0 || length == NULL) {
        return PS_ERR_INVALID;
    }
    out.buffer = params;
    out.capacity = capacity;
    out.used = 0;
    out.ok = true;
    params[0] = '\0';
    switch (intent->kind) {
    case PS_INTENT_PRINT_START:
        if (intent->data.print_start.truncated) {
            return PS_ERR_INVALID;
        }
        if (intent->data.print_start.bed_mesh || intent->data.print_start.level ||
            intent->data.print_start.purge) {
            *method = PS_CMD_GCODE_SCRIPT;
            script[0] = '\0';
            if (intent->data.print_start.level) {
                script_format(script, sizeof(script), "G28\n");
            }
            if (intent->data.print_start.bed_mesh) {
                script_format(script, sizeof(script), "BED_MESH_CALIBRATE\n");
            }
            if (intent->data.print_start.purge) {
                script_format(script, sizeof(script), "PURGE_LINE\n");
            }
            script_format(script, sizeof(script), "SDCARD_PRINT_FILE FILENAME=\"%s\"",
                          intent->data.print_start.filename);
            if (strlen(script) >= sizeof(script) - 1) {
                return PS_ERR_TOO_LARGE;
            }
            writer_text(&out, "{\"script\":");
            writer_json_string(&out, script);
            writer_text(&out, "}");
            break;
        }
        *method = PS_CMD_PRINT_START;
        writer_text(&out, "{\"filename\":");
        writer_json_string(&out, intent->data.print_start.filename);
        writer_text(&out, "}");
        break;
    case PS_INTENT_QUEUE_ADD:
        if (intent->data.print_start.truncated) {
            return PS_ERR_INVALID;
        }
        *method = PS_CMD_QUEUE_ADD;
        writer_text(&out, "{\"filenames\":[");
        writer_json_string(&out, intent->data.print_start.filename);
        writer_text(&out, "]}");
        break;
    case PS_INTENT_HOST_REBOOT:
        *method = PS_CMD_MACHINE_REBOOT;
        writer_text(&out, "{}");
        break;
    case PS_INTENT_HOST_SHUTDOWN:
        *method = PS_CMD_MACHINE_SHUTDOWN;
        writer_text(&out, "{}");
        break;
    case PS_INTENT_PRINT_PAUSE:
        *method = PS_CMD_PRINT_PAUSE;
        writer_text(&out, "{}");
        break;
    case PS_INTENT_PRINT_RESUME:
        *method = PS_CMD_PRINT_RESUME;
        writer_text(&out, "{}");
        break;
    case PS_INTENT_PRINT_CANCEL:
        *method = PS_CMD_PRINT_CANCEL;
        writer_text(&out, "{}");
        break;
    case PS_INTENT_ESTOP:
        if (intent->data.estop.mode == PS_ESTOP_SAFE) {
            *method = PS_CMD_GCODE_SCRIPT;
            error = encode_gcode(intent, caps, script, sizeof(script));
            writer_text(&out, "{\"script\":");
            writer_json_string(&out, script);
            writer_text(&out, "}");
        } else if (intent->data.estop.mode == PS_ESTOP_PROMPT ||
                   intent->data.estop.mode == PS_ESTOP_HARD) {
            *method = PS_CMD_EMERGENCY_STOP;
            writer_text(&out, "{}");
        } else {
            return PS_ERR_INVALID;
        }
        break;
    case PS_INTENT_UPDATE_COMPONENT:
        *method = PS_CMD_UPDATE_CLIENT;
        writer_text(&out, "{\"name\":");
        writer_json_string(&out, intent->data.update.name);
        writer_text(&out, "}");
        break;
    case PS_INTENT_UPDATE_ALL:
        *method = PS_CMD_UPDATE_ALL;
        writer_text(&out, "{}");
        break;
    case PS_INTENT_UPDATE_REFRESH:
        *method = PS_CMD_UPDATE_REFRESH;
        writer_text(&out, "{}");
        break;
    case PS_INTENT_POWER_TOGGLE:
        *method = PS_CMD_DEVICE_POWER;
        writer_text(&out, "{\"device\":");
        writer_json_string(&out, intent->data.power.device);
        writer_text(&out, ",\"action\":");
        writer_json_string(&out, intent->data.power.on ? "on" : "off");
        writer_text(&out, "}");
        break;
    case PS_INTENT_FILE_DELETE:
        *method = PS_CMD_FILES_DELETE;
        writer_text(&out, "{\"path\":");
        writer_json_string(&out, intent->data.file_delete.path);
        writer_text(&out, "}");
        break;
    case PS_INTENT_FILE_COPY:
        *method = PS_CMD_FILES_COPY;
        writer_text(&out, "{\"source\":");
        writer_json_string(&out, intent->data.file_copy.source);
        writer_text(&out, ",\"dest\":");
        writer_json_string(&out, intent->data.file_copy.dest);
        writer_text(&out, "}");
        break;
    case PS_INTENT_SPOOL_WEIGHT:
        *method = PS_CMD_SPOOLMAN_PROXY;
        writer_text(&out, "{\"request_method\":\"PATCH\",\"path\":\"/v1/spool/");
        writer_format(&out, "%u", (unsigned)intent->data.spool_weight.spool_id);
        writer_text(&out, "\",\"body\":{\"remaining_weight\":");
        writer_format(&out, "%.1f", (double)intent->data.spool_weight.remaining_g);
        writer_text(&out, "}}");
        break;
    default:
        *method = PS_CMD_GCODE_SCRIPT;
        error = encode_gcode(intent, caps, script, sizeof(script));
        if (error == PS_OK && (script[0] == '\0' || strlen(script) >= sizeof(script) - 1)) {
            return PS_ERR_TOO_LARGE;
        }
        writer_text(&out, "{\"script\":");
        writer_json_string(&out, script);
        writer_text(&out, "}");
        break;
    }
    if (error != PS_OK) {
        return error;
    }
    if (!out.ok) {
        return PS_ERR_TOO_LARGE;
    }
    *length = out.used;
    return PS_OK;
}
