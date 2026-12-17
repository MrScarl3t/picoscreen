/*
 * Purpose: Persists the discovered hardware profile (fb, touch, backlight, panel geometry).
 * Ownership: Callers own ps_device_cfg; parsing/formatting use bounded stack buffers only.
 * Threading: Pure per-instance functions except detection, which only reads sysfs/proc.
 * Lifetime: No heap; load/save use fixed buffers and atomic tmp+fsync+rename at mode 0644.
 * Related: config/ps_settings.h, config/settings.def, layout/ps_layout.h.
 */
#ifndef PS_DEVICE_CFG_H
#define PS_DEVICE_CFG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_DEVICE_CFG_MAX_BYTES 2048
#define PS_DEVICE_CFG_PATH_MAX 192

typedef struct ps_device_cfg {
    char fb_path[64];
    int32_t native_width;
    int32_t native_height;
    int32_t display_rotate;
    int32_t screen_diagonal_tenths;
    char present_mode[12];
    char evdev_path[64];
    char backlight_path[96];
    char board_id[32];
    bool valid;
} ps_device_cfg;

/* Fills the profile with safe defaults (/dev/fb0, pwrite, unknown board). */
void ps_device_cfg_defaults(ps_device_cfg *cfg);
/* Parses flat key: value / key = value text; rejects malformed or out-of-range input. */
ps_err_t ps_device_cfg_parse(ps_device_cfg *cfg, const char *text);
/* Formats the canonical nine-line profile; returns PS_ERR_TOO_LARGE if truncated. */
ps_err_t ps_device_cfg_format(const ps_device_cfg *cfg, char *buffer, size_t capacity,
                              size_t *out_length);
/* Loads a file; missing/invalid input falls back to defaults and returns an error. */
ps_err_t ps_device_cfg_load(ps_device_cfg *cfg, const char *path);
/* Writes atomically via <path>.tmp, fsync, rename; mode 0644. */
ps_err_t ps_device_cfg_save(const char *path, const ps_device_cfg *cfg);
/* Read-only sysfs/proc detection; PICOSCREEN_BOARD_ID overrides board id for tests. */
ps_err_t ps_device_cfg_detect(ps_device_cfg *cfg);
/* Loads device_path, else profile_path, else detect(), then saves device_path when set. */
ps_err_t ps_device_cfg_seed(ps_device_cfg *cfg, const char *profile_path, const char *device_path);

#endif /* PS_DEVICE_CFG_H */
