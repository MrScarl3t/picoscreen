/*
 * Purpose: Parses and validates the flat key: value hardware profile format.
 * Ownership: Writes only into the caller-supplied ps_device_cfg instance.
 * Threading: Pure per-instance parser; no globals or synchronization.
 * Lifetime: Bounded stack line buffer only; never allocates heap memory.
 * Related: config/ps_device_cfg.h, config/ps_device_cfg.c.
 */
#include "config/ps_device_cfg.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PS_DEVICE_LINE_MAX 160

static bool safe_text(const char *text) {
    const unsigned char *cursor = (const unsigned char *)text;
    for (; *cursor != '\0'; cursor++) {
        if (*cursor < 0x20u || *cursor >= 0x7fu || *cursor == '|') {
            return false;
        }
    }
    return true;
}

static bool copy_text(char *out, size_t cap, const char *text) {
    size_t length;
    if (out == NULL || cap == 0 || text == NULL || !safe_text(text)) {
        return false;
    }
    length = strlen(text);
    if (length >= cap) {
        return false;
    }
    memcpy(out, text, length + 1);
    return true;
}

static bool valid_rotate(int32_t value) {
    return value == 0 || value == 90 || value == 180 || value == 270;
}

/* A 1000 mm by 1000 mm framebuffer panel rounds to 557 tenths of an inch. */
#define PS_MAX_PANEL_TENTHS 557

static bool valid_diagonal(int32_t value) {
    return value >= 0 && value <= PS_MAX_PANEL_TENTHS;
}

static bool parse_i32(const char *text, int32_t *out) {
    char *end = NULL;
    long value;
    if (text == NULL || text[0] == '\0') {
        return false;
    }
    value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < 0 || value > 16384) {
        return false;
    }
    *out = (int32_t)value;
    return true;
}

static bool parse_diagonal_in(const char *text, int32_t *out) {
    char *end = NULL;
    double inches;
    if (text == NULL || text[0] == '\0') {
        return false;
    }
    inches = strtod(text, &end);
    if (end == text || *end != '\0' || !(inches >= 0.0 && inches <= PS_MAX_PANEL_TENTHS / 10.0)) {
        return false;
    }
    *out = (int32_t)(inches * 10.0 + 0.5);
    return valid_diagonal(*out);
}

static char *trim(char *text) {
    char *end;
    while (*text != '\0' && isspace((unsigned char)*text)) {
        text++;
    }
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';
    return text;
}

static ps_err_t apply_key(ps_device_cfg *cfg, const char *key, const char *value) {
    int32_t number;
    if (strcmp(key, "fb_path") == 0) {
        return copy_text(cfg->fb_path, sizeof(cfg->fb_path), value) ? PS_OK : PS_ERR_INVALID;
    }
    if (strcmp(key, "native_width") == 0) {
        if (!parse_i32(value, &number)) {
            return PS_ERR_INVALID;
        }
        cfg->native_width = number;
        return PS_OK;
    }
    if (strcmp(key, "native_height") == 0) {
        if (!parse_i32(value, &number)) {
            return PS_ERR_INVALID;
        }
        cfg->native_height = number;
        return PS_OK;
    }
    if (strcmp(key, "display_rotate") == 0) {
        if (!parse_i32(value, &number) || !valid_rotate(number)) {
            return PS_ERR_INVALID;
        }
        cfg->display_rotate = number;
        return PS_OK;
    }
    if (strcmp(key, "screen_diagonal_tenths") == 0 || strcmp(key, "screen_diagonal_in") == 0) {
        bool from_inches = strcmp(key, "screen_diagonal_in") == 0;
        if (from_inches ? !parse_diagonal_in(value, &number) : !parse_i32(value, &number)) {
            return PS_ERR_INVALID;
        }
        if (!valid_diagonal(number)) {
            return PS_ERR_INVALID;
        }
        cfg->screen_diagonal_tenths = number;
        return PS_OK;
    }
    if (strcmp(key, "present_mode") == 0) {
        if (strcmp(value, "pwrite") != 0 && strcmp(value, "mmap") != 0) {
            return PS_ERR_INVALID;
        }
        return copy_text(cfg->present_mode, sizeof(cfg->present_mode), value) ? PS_OK
                                                                              : PS_ERR_INVALID;
    }
    if (strcmp(key, "evdev_path") == 0) {
        return copy_text(cfg->evdev_path, sizeof(cfg->evdev_path), value) ? PS_OK : PS_ERR_INVALID;
    }
    if (strcmp(key, "backlight_path") == 0) {
        return copy_text(cfg->backlight_path, sizeof(cfg->backlight_path), value) ? PS_OK
                                                                                  : PS_ERR_INVALID;
    }
    if (strcmp(key, "board_id") == 0) {
        return copy_text(cfg->board_id, sizeof(cfg->board_id), value) ? PS_OK : PS_ERR_INVALID;
    }
    return PS_ERR_INVALID;
}

void ps_device_cfg_defaults(ps_device_cfg *cfg) {
    if (cfg == NULL) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    (void)snprintf(cfg->fb_path, sizeof(cfg->fb_path), "%s", "/dev/fb0");
    (void)snprintf(cfg->present_mode, sizeof(cfg->present_mode), "%s", "pwrite");
    (void)snprintf(cfg->board_id, sizeof(cfg->board_id), "%s", "unknown");
    cfg->valid = true;
}

ps_err_t ps_device_cfg_parse(ps_device_cfg *cfg, const char *text) {
    ps_device_cfg temp;
    const char *line;
    if (cfg == NULL || text == NULL) {
        return PS_ERR_INVALID;
    }
    if (strlen(text) > PS_DEVICE_CFG_MAX_BYTES) {
        return PS_ERR_TOO_LARGE;
    }
    ps_device_cfg_defaults(&temp);
    line = text;
    while (*line != '\0') {
        const char *end = strchr(line, '\n');
        size_t length = end != NULL ? (size_t)(end - line) : strlen(line);
        char buffer[PS_DEVICE_LINE_MAX];
        char *separator;
        char *key;
        char *value;
        if (length >= sizeof(buffer)) {
            return PS_ERR_TOO_LARGE;
        }
        memcpy(buffer, line, length);
        buffer[length] = '\0';
        key = trim(buffer);
        if (*key != '\0' && *key != '#' && *key != ';') {
            separator = strpbrk(key, ":=");
            if (separator == NULL) {
                return PS_ERR_INVALID;
            }
            *separator = '\0';
            value = trim(separator + 1);
            key = trim(key);
            if (*key == '\0' || apply_key(&temp, key, value) != PS_OK) {
                return PS_ERR_INVALID;
            }
        }
        if (end == NULL) {
            break;
        }
        line = end + 1;
    }
    temp.valid = true;
    *cfg = temp;
    return PS_OK;
}
