/*
 * Purpose: Serializes the hardware profile into the canonical flat text format.
 * Ownership: Appends into caller-provided buffer; never allocates or retains pointers.
 * Threading: Reentrant; no shared state.
 * Lifetime: Output remains valid for the caller's buffer lifetime.
 * Related: config/ps_device_cfg.h, config/ps_device_cfg_parse.c.
 */
#include "config/ps_device_cfg.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static ps_err_t append(char *buffer, size_t capacity, size_t *used, const char *format, ...) {
    va_list args;
    int written;
    size_t remaining;
    if (*used >= capacity) {
        return PS_ERR_TOO_LARGE;
    }
    remaining = capacity - *used;
    va_start(args, format);
    written = vsnprintf(buffer + *used, remaining, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= remaining) {
        return PS_ERR_TOO_LARGE;
    }
    *used += (size_t)written;
    return PS_OK;
}

ps_err_t ps_device_cfg_format(const ps_device_cfg *cfg, char *buffer, size_t capacity,
                              size_t *out_length) {
    char diagonal[16];
    int32_t tenths = cfg != NULL ? cfg->screen_diagonal_tenths : 0;
    size_t used = 0;
    ps_err_t result;
    if (cfg == NULL || buffer == NULL || capacity == 0) {
        return PS_ERR_INVALID;
    }
    if (tenths <= 0) {
        (void)snprintf(diagonal, sizeof(diagonal), "%s", "0");
    } else {
        (void)snprintf(diagonal, sizeof(diagonal), "%ld.%ld", (long)(tenths / 10),
                       (long)(tenths % 10));
    }
    result = append(buffer, capacity, &used,
                    "# PicoScreen hardware profile\n"
                    "fb_path: %s\n"
                    "native_width: %ld\n"
                    "native_height: %ld\n"
                    "display_rotate: %ld\n"
                    "screen_diagonal_in: %s\n"
                    "present_mode: %s\n"
                    "evdev_path: %s\n"
                    "backlight_path: %s\n"
                    "board_id: %s\n",
                    cfg->fb_path, (long)cfg->native_width, (long)cfg->native_height,
                    (long)cfg->display_rotate, diagonal, cfg->present_mode, cfg->evdev_path,
                    cfg->backlight_path, cfg->board_id);
    if (result != PS_OK) {
        return result;
    }
    if (out_length != NULL) {
        *out_length = used;
    }
    return PS_OK;
}
