/*
 * Purpose: Declares the production runtime options, entry point, and stop hook.
 * Ownership: main owns the options; ps_app_run owns all runtime resources.
 * Threading: One UI thread; ps_app_request_stop is the only signal-safe entry.
 * Lifetime: Resources open and close inside ps_app_run; options are copied.
 * Related: app/ps_app.c, app/ps_app_cli.c, platform/ps_fbdev.h.
 */
#ifndef PS_APP_H
#define PS_APP_H

#include <stdbool.h>
#include <stdint.h>

#include "config/ps_settings.h"
#include "core/ps_err.h"
#include "platform/ps_evdev.h"
#include "platform/ps_fbdev.h"

typedef struct ps_app_options {
    char config_path[192];
    char layout_path[192];
    char policy_path[192];
    char url[192];
    char fb_path[PS_FBDEV_PATH_MAX];
    char touch_path[PS_EVDEV_PATH_MAX];
    ps_settings settings;
    int32_t rotation;
    bool rotation_explicit;
    bool read_only;
    bool help;
    int32_t bench_seconds;
    int32_t width;
    int32_t height;
} ps_app_options;

/* Runs the single-threaded poll() loop until SIGINT/SIGTERM or bench end. */
ps_err_t ps_app_run(const ps_app_options *options);
/* Signal-safe: writes the self-pipe when available and latches a stop. */
void ps_app_request_stop(void);

#endif /* PS_APP_H */
