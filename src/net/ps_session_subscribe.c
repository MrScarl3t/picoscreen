#include "net/ps_moonraker_parse_internal.h"
#include "net/ps_sensor_parse.h"
#include "net/ps_session_internal.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static bool wanted_object(const char *name) {
    static const char *const CORE[] = {
        "print_stats",    "display_status", "virtual_sdcard", "toolhead",
        "gcode_move",     "webhooks",       "configfile",     "mcu",
        "exclude_object", "bed_mesh"};
    size_t index;
    for (index = 0; index < sizeof(CORE) / sizeof(CORE[0]); index++) {
        if (strcmp(name, CORE[index]) == 0) {
            return true;
        }
    }
    return is_temperature_host(name) || strncmp(name, "extruder", 8) == 0 ||
           strcmp(name, "heater_bed") == 0 || strstr(name, "chamber") != NULL ||
           strstr(name, "fan") != NULL || strncmp(name, "temperature_sensor", 18) == 0 ||
           strncmp(name, "output_pin", 10) == 0 || strstr(name, "led") != NULL ||
           strstr(name, "neopixel") != NULL || strstr(name, "dotstar") != NULL;
}

typedef struct builder {
    char *buffer;
    size_t capacity;
    size_t used;
    bool ok;
} builder;

static void append_text(builder *out, const char *text) {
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

static void append_format(builder *out, const char *format, ...) {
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

static void append_string(builder *out, const char *text) {
    append_text(out, "\"");
    while (*text != '\0' && out->ok) {
        unsigned char character = (unsigned char)*text++;
        if (character == '"' || character == '\\') {
            char escaped[3] = {'\\', (char)character, '\0'};
            append_text(out, escaped);
        } else if (character < 0x20u) {
            append_format(out, "\\u%04x", (unsigned)character);
        } else if (out->used + 1 >= out->capacity) {
            out->ok = false;
        } else {
            out->buffer[out->used++] = (char)character;
            out->buffer[out->used] = '\0';
        }
    }
    append_text(out, "\"");
}

ps_err_t ps_session_send_subscribe(ps_session *session) {
    const size_t capacity = PS_SESSION_TX_BYTES - 128;
    builder out;
    bool first = true;
    size_t index;
    if (session == NULL) {
        return PS_ERR_INVALID;
    }
    char *params = malloc(capacity);
    if (params == NULL)
        return PS_ERR_NOMEM;
    out.buffer = params;
    out.capacity = capacity;
    out.used = 0;
    out.ok = true;
    append_text(&out, "{\"objects\":{");
    for (index = 0; index < session->capabilities.object_count; index++) {
        const char *name = session->capabilities.objects[index];
        if (!wanted_object(name)) {
            continue;
        }
        if (!first) {
            append_text(&out, ",");
        }
        first = false;
        append_string(&out, name);
        if (strcmp(name, "configfile") == 0) {
            append_text(&out, ":[\"warnings\",\"save_config_pending\"]");
        } else if (strcmp(name, "mcu") == 0) {
            append_text(&out, ":[\"app\",\"mcu_version\"]");
        } else if (strcmp(name, "bed_mesh") == 0) {
            append_text(&out, ":[\"probed_matrix\",\"profile_name\"]");
        } else {
            append_text(&out, ":null");
        }
    }
    append_text(&out, "}}");
    ps_err_t error = out.ok && !first
                         ? ps_session_send_request(session, "printer.objects.subscribe", params)
                         : PS_ERR_PROTOCOL;
    free(params);
    return error;
}
