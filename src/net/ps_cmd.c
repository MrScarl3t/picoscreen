/*
 * Purpose: Serializes command intents into strict JSON-RPC parameter objects.
 * Ownership: Mutates only caller-provided buffers; no persistent state.
 * Threading: Pure; called from the single session owner thread.
 * Lifetime: Encoded text lives in the caller's params buffer.
 * Related: net/ps_cmd.h, net/ps_session_cmd.c.
 */
#include "net/ps_cmd_internal.h"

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
    case PS_CMD_QUEUE_CLEAR:
        return "server.job_queue.delete_job";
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
                ps_cmd_script_format(script, sizeof(script), "G28\n");
            }
            if (intent->data.print_start.bed_mesh) {
                ps_cmd_script_format(script, sizeof(script), "BED_MESH_CALIBRATE\n");
            }
            if (intent->data.print_start.purge) {
                ps_cmd_script_format(script, sizeof(script), "PURGE_LINE\n");
            }
            ps_cmd_script_format(script, sizeof(script), "SDCARD_PRINT_FILE FILENAME=\"%s\"",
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
    case PS_INTENT_QUEUE_CLEAR:
        *method = PS_CMD_QUEUE_CLEAR;
        writer_text(&out, "{\"all\":true}");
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
            error = ps_cmd_encode_gcode(intent, caps, script, sizeof(script));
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
        error = ps_cmd_encode_gcode(intent, caps, script, sizeof(script));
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
