/*
 * Purpose: Parses bounded raw Klipper INI config files into ps_calibration.
 * Ownership: Updates the caller's session calibration sidecar; copies values.
 * Threading: Single session owner thread; no globals or allocation.
 * Lifetime: Consumes the supplied body immediately; retains no pointers.
 * Related: net/ps_session_calcfg_apply.c, net/ps_session_calcfg_internal.h.
 */
#include "net/ps_session_internal.h"

#include <stddef.h>
#include <string.h>
#include <strings.h>

#include "net/ps_session_calcfg_internal.h"
static void process_line(ps_calcfg_ctx *ctx, char *line) {
    char *comment;
    char *colon;
    char *equals;
    char *key;
    char *value;
    char section[24];
    ps_calibration *cal = ctx->cal;
    if (strncmp(line, "#*#", 3) == 0) {
        line += 3;
        if (*line == ' ') {
            line++;
        }
    } else {
        comment = strpbrk(line, "#;");
        if (comment != NULL) {
            *comment = '\0';
        }
    }
    while (*line == ' ' || *line == '\t') {
        line++;
    }
    if (*line == '\0' || *line == '\r' || *line == '\n') {
        return;
    }
    if (*line == '[') {
        char *close = strchr(line, ']');
        size_t length;
        ps_calcfg_flush_pid(ctx);
        if (close == NULL) {
            ctx->section = PS_CALCFG_SEC_NONE;
            return;
        }
        length = (size_t)(close - line - 1);
        if (length >= sizeof(section)) {
            length = sizeof(section) - 1;
        }
        memcpy(section, line + 1, length);
        section[length] = '\0';
        while (length > 0 && (section[length - 1] == ' ' || section[length - 1] == '\t')) {
            section[--length] = '\0';
        }
        memcpy(ctx->section_name, section, length + 1);
        ctx->section = ps_calcfg_section_for(section);
        if (ctx->section == PS_CALCFG_SEC_PROBE) {
            cal->probe_present = true;
        } else if (ctx->section == PS_CALCFG_SEC_EXTRUDER) {
            cal->extruder_present = true;
        } else if (ctx->section == PS_CALCFG_SEC_HEATER_BED) {
            cal->bed_present = true;
        } else if (ctx->section == PS_CALCFG_SEC_BED_MESH) {
            cal->bed_mesh_present = true;
        } else if (ctx->section == PS_CALCFG_SEC_SHAPER) {
            cal->input_shaper_present = true;
        }
        if (ctx->section != PS_CALCFG_SEC_NONE) {
            cal->seen = true;
        }
        return;
    }
    colon = strchr(line, ':');
    equals = strchr(line, '=');
    if (equals != NULL && (colon == NULL || equals < colon)) {
        colon = equals;
    }
    if (colon == NULL || ctx->section == PS_CALCFG_SEC_NONE) {
        return;
    }
    *colon = '\0';
    key = line;
    {
        size_t key_length = strlen(key);
        while (key_length > 0 && (key[key_length - 1] == ' ' || key[key_length - 1] == '\t')) {
            key[--key_length] = '\0';
        }
    }
    value = colon + 1;
    while (*value == ' ' || *value == '\t') {
        value++;
    }
    {
        size_t length = strlen(value);
        while (length > 0 && (value[length - 1] == '\n' || value[length - 1] == '\r' ||
                              value[length - 1] == ' ' || value[length - 1] == '\t')) {
            value[--length] = '\0';
        }
    }
    if (ctx->section == PS_CALCFG_SEC_BED_MESH) {
        ps_calcfg_apply_bed_mesh(ctx, key, value);
    } else if (ctx->section == PS_CALCFG_SEC_SHAPER) {
        ps_calcfg_apply_shaper(ctx, key, value);
    } else if (ctx->section == PS_CALCFG_SEC_PROBE) {
        ps_calcfg_apply_probe(ctx, ctx->section_name, key, value);
    } else if (ctx->section == PS_CALCFG_SEC_EXTRUDER) {
        ps_calcfg_apply_extruder(ctx, key, value);
    } else if (ctx->section == PS_CALCFG_SEC_HEATER_BED) {
        ps_calcfg_apply_heater(ctx, key, value);
    }
}

void ps_session_apply_calibration_cfg(ps_session *session, const char *cfg, size_t len) {
    ps_calibration *cal;
    ps_calcfg_ctx ctx;
    size_t offset = 0;
    char line[256];
    if (session == NULL || cfg == NULL || len == 0) {
        return;
    }
    cal = ps_session_calibration_edit(session);
    if (cal == NULL) {
        return;
    }
    memset(&ctx, 0, sizeof(ctx));
    ctx.cal = cal;
    while (offset < len) {
        size_t length = 0;
        while (offset + length < len && cfg[offset + length] != '\n' && length < sizeof(line) - 1) {
            line[length] = cfg[offset + length];
            length++;
        }
        line[length] = '\0';
        while (offset < len && cfg[offset] != '\n') {
            offset++;
        }
        if (offset < len && cfg[offset] == '\n') {
            offset++;
        }
        process_line(&ctx, line);
    }
    ps_calcfg_flush_pid(&ctx);
    if (cal->shaper_type_x[0] != '\0' && cal->shaper_freq_x > 0.0f) {
        cal->shaper_x_valid = true;
    }
    if (cal->shaper_type_y[0] != '\0' && cal->shaper_freq_y > 0.0f) {
        cal->shaper_y_valid = true;
    }
    if (strcasecmp(cal->extruder_control, "mpc") == 0 || strcasecmp(cal->bed_control, "mpc") == 0) {
        session->capabilities.flags |= PS_CAP_MPC;
    }
}
