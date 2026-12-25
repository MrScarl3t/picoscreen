/*
 * Purpose: Applies and persists the discovered device profile around hardware open.
 * Ownership: Mutates only the caller-owned ps_app profile and path buffers.
 * Threading: Single-threaded startup/UI thread; file saves are atomic and bounded.
 * Lifetime: Profile data lives in ps_app.
 * Related: app/ps_app_device.h, config/ps_device_cfg.h, layout/ps_layout.h.
 */
#include "app/ps_app_device.h"
#include "core/ps_str.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/ps_app_internal.h"
#include "config/ps_device_cfg.h"
#include "config/ps_settings.h"
#include "layout/ps_layout.h"

static void derive_device_path(ps_app *app) {
    const char *env = getenv("PICOSCREEN_DEVICE_CFG");
    const char *config = app->options.config_path;
    const char *slash;
    int written;
    app->device_cfg_path[0] = '\0';
    if (env != NULL && env[0] != '\0' && strlen(env) < sizeof(app->device_cfg_path)) {
        ps_copy_text(app->device_cfg_path, sizeof(app->device_cfg_path), env);
        return;
    }
    slash = config != NULL ? strrchr(config, '/') : NULL;
    if (config != NULL) {
        static const char suffix[] = "/var/.picoscreen.cfg";
        size_t cfg_len = strlen(config);
        size_t suffix_len = sizeof(suffix) - 1u;
        if (cfg_len >= suffix_len && strcmp(config + cfg_len - suffix_len, suffix) == 0) {
            size_t root_len = cfg_len - suffix_len;
            written = snprintf(app->device_cfg_path, sizeof(app->device_cfg_path),
                               "%.*s/etc/picoscreen/device.cfg", (int)root_len, config);
            if (written < 0 || (size_t)written >= sizeof(app->device_cfg_path))
                app->device_cfg_path[0] = '\0';
            return;
        }
    }
    if (config == NULL || config[0] == '\0' || slash == NULL) {
        ps_copy_text(app->device_cfg_path, sizeof(app->device_cfg_path),
                     "/etc/picoscreen/device.cfg");
        return;
    }
    {
        size_t prefix = (size_t)(slash - config) + 1u;
        if (prefix + strlen("device.cfg") >= sizeof(app->device_cfg_path)) {
            ps_copy_text(app->device_cfg_path, sizeof(app->device_cfg_path),
                         "/etc/picoscreen/device.cfg");
            return;
        }
        written = snprintf(app->device_cfg_path, sizeof(app->device_cfg_path), "%.*sdevice.cfg",
                           (int)prefix, config);
        if (written < 0 || (size_t)written >= sizeof(app->device_cfg_path)) {
            app->device_cfg_path[0] = '\0';
        }
    }
}

static bool rotation_valid_nonzero(int32_t rotation) {
    return rotation == 90 || rotation == 180 || rotation == 270;
}

bool ps_app_device_prepare(ps_app *app) {
    bool config_changed = false;
    if (app == NULL || app->bench) {
        return false;
    }
    derive_device_path(app);
    app->device_cfg_ready = false;
    (void)ps_device_cfg_seed(&app->device_cfg, NULL, app->device_cfg_path);
    if (app->options.fb_path[0] == '\0' && app->device_cfg.fb_path[0] != '\0') {
        ps_copy_text(app->options.fb_path, sizeof(app->options.fb_path), app->device_cfg.fb_path);
    }
    if (app->options.touch_path[0] == '\0' && app->device_cfg.evdev_path[0] != '\0') {
        ps_copy_text(app->options.touch_path, sizeof(app->options.touch_path),
                     app->device_cfg.evdev_path);
    }
    if (!app->options.rotation_explicit && app->options.rotation == 0 &&
        rotation_valid_nonzero(app->device_cfg.display_rotate) &&
        ps_setting_set_int(&app->options.settings, PS_SET_DISPLAY_ROTATE,
                           app->device_cfg.display_rotate) == PS_OK) {
        app->options.rotation = app->device_cfg.display_rotate;
        config_changed = true;
    }
    return config_changed;
}

static bool profile_differs(const ps_device_cfg *before, const ps_device_cfg *after) {
    int32_t before_diagonal = before->screen_diagonal_tenths;
    int32_t after_diagonal = after->screen_diagonal_tenths;
    /* Compare the fields written by ps_device_cfg_format, including its auto value. */
    return strcmp(before->fb_path, after->fb_path) != 0 ||
           before->native_width != after->native_width ||
           before->native_height != after->native_height ||
           before->display_rotate != after->display_rotate ||
           (before_diagonal != after_diagonal && (before_diagonal > 0 || after_diagonal > 0)) ||
           strcmp(before->present_mode, after->present_mode) != 0 ||
           strcmp(before->evdev_path, after->evdev_path) != 0 ||
           strcmp(before->backlight_path, after->backlight_path) != 0 ||
           strcmp(before->board_id, after->board_id) != 0;
}

void ps_app_device_save(ps_app *app) {
    if (app == NULL || !app->device_cfg_ready || app->device_cfg_path[0] == '\0') {
        return;
    }
    ps_err_t error = ps_device_cfg_save(app->device_cfg_path, &app->device_cfg);
    if (error != PS_OK)
        fprintf(stderr, "picoscreen: could not save device.cfg: %s\n", ps_err_name(error));
}

static int32_t resolved_diagonal(const ps_app *app, int32_t setting) {
    int32_t configured = setting;
    if (configured <= 0)
        configured = app->device_cfg.screen_diagonal_tenths;
    if (configured <= 0)
        configured = app->fb.reported_diagonal_tenths;
    return ps_layout_screen_diagonal_tenths(configured, app->fb.width, app->fb.height);
}

void ps_app_device_sync(ps_app *app) {
    ps_device_cfg next;
    bool changed;
    if (app == NULL || app->bench) {
        return;
    }
    next = app->device_cfg;
    if (app->fb.path[0] != '\0') {
        ps_copy_text(next.fb_path, sizeof(next.fb_path), app->fb.path);
    }
    next.native_width = app->fb.phys_w;
    next.native_height = app->fb.phys_h;
    next.display_rotate = app->options.rotation;
    ps_copy_text(next.present_mode, sizeof(next.present_mode),
                 app->fb.pwrite_mode ? "pwrite" : "mmap");
    if (app->touch_ready && app->options.touch_path[0] != '\0') {
        ps_copy_text(next.evdev_path, sizeof(next.evdev_path), app->options.touch_path);
    }
    if (app->backlight.path[0] != '\0') {
        ps_copy_text(next.backlight_path, sizeof(next.backlight_path), app->backlight.path);
    }
    next.screen_diagonal_tenths = resolved_diagonal(
        app, ps_setting_get_int(&app->options.settings, PS_SET_SCREEN_DIAGONAL_IN));
    next.valid = true;
    changed = profile_differs(&app->device_cfg, &next);
    app->device_cfg = next;
    app->device_cfg_ready = true;
    if (changed) {
        ps_app_device_save(app);
    }
}

void ps_app_device_set_rotation(ps_app *app, int32_t rotation) {
    if (app == NULL || app->device_cfg.display_rotate == rotation) {
        return;
    }
    app->device_cfg.display_rotate = rotation;
    if (app->device_cfg_ready) {
        ps_app_device_save(app);
    }
}

void ps_app_device_set_diagonal(ps_app *app, int32_t tenths) {
    int32_t resolved;
    if (app == NULL) {
        return;
    }
    resolved = resolved_diagonal(app, tenths);
    if (app->device_cfg.screen_diagonal_tenths == resolved) {
        return;
    }
    app->device_cfg.screen_diagonal_tenths = resolved;
    if (app->device_cfg_ready) {
        ps_app_device_save(app);
    }
}

void ps_app_device_sync_settings(ps_app *app) {
    int32_t rotation;
    int32_t diagonal_setting;
    int32_t diagonal;
    bool changed = false;
    if (app == NULL) {
        return;
    }
    rotation = app->options.rotation;
    diagonal_setting = ps_setting_get_int(&app->options.settings, PS_SET_SCREEN_DIAGONAL_IN);
    diagonal = resolved_diagonal(app, diagonal_setting);
    if (app->device_cfg.display_rotate != rotation) {
        app->device_cfg.display_rotate = rotation;
        changed = true;
    }
    if (app->device_cfg.screen_diagonal_tenths != diagonal) {
        app->device_cfg.screen_diagonal_tenths = diagonal;
        changed = true;
    }
    if (changed && app->device_cfg_ready) {
        ps_app_device_save(app);
    }
}
