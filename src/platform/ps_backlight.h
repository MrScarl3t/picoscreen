/*
 * Purpose: Owns sysfs backlight control plus idle dim/screen-off power policy.
 * Ownership: The caller owns both structs; the module owns the optional fd.
 * Threading: Single-owner; writes are synchronous and may be a no-op.
 * Lifetime: fd closes in ps_backlight_close; no heap.
 * Related: platform/ps_backlight.c, app/ps_app.c, config/settings.def.
 */
#ifndef PS_BACKLIGHT_H
#define PS_BACKLIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_BACKLIGHT_PATH_MAX 192

typedef struct ps_backlight {
    int fd;
    int32_t max_value;
    int32_t percent;
    int32_t applied;
    char path[PS_BACKLIGHT_PATH_MAX];
} ps_backlight;

typedef enum ps_power_state {
    PS_POWER_AWAKE = 0,
    PS_POWER_DIM = 1,
    PS_POWER_OFF = 2
} ps_power_state;

typedef struct ps_power {
    int64_t dim_after_ms;
    int64_t off_after_ms;
    int32_t dim_percent;
    int64_t last_activity_ms;
    ps_power_state state;
    bool swallow;
} ps_power;

/* Finds the first writable /sys/class/backlight device; NULL when absent. */
const char *ps_backlight_discover(char *path, size_t capacity);
/* Percent-to-raw scaling with clamping; usable without hardware. */
int32_t ps_backlight_value(int32_t percent, int32_t max_value);
/* Opens a device by directory or brightness path; NULL auto-discovers. */
ps_err_t ps_backlight_open(ps_backlight *bl, const char *path, int32_t percent);
/* Applies a 0..100 percent level; returns false when hardware is absent. */
bool ps_backlight_set(ps_backlight *bl, int32_t percent);
/* Applies a temporary level without changing the restore percentage. */
bool ps_backlight_apply(ps_backlight *bl, int32_t percent);
void ps_backlight_close(ps_backlight *bl);

/* auto_sleep_s <= 0 disables dimming entirely. */
void ps_power_init(ps_power *power, int32_t auto_sleep_s, int32_t dim_percent);
/* Updates dim/off thresholds live; preserves dim_percent, last_activity, state. */
void ps_power_set_auto_sleep(ps_power *power, int32_t auto_sleep_s);
/* Returns false for a wake tap that must not reach the UI. */
bool ps_power_touch(ps_power *power, ps_backlight *bl, bool pressed, int64_t now);
/* Advances idle timers and applies dim/off levels. */
void ps_power_step(ps_power *power, ps_backlight *bl, int64_t now);
/* Forces an immediate wake and backlight restore. */
void ps_power_wake(ps_power *power, ps_backlight *bl, int64_t now);

#endif /* PS_BACKLIGHT_H */
