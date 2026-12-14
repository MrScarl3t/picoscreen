/*
 * Purpose: Runs the production single-threaded poll() loop for PicoScreen.
 * Ownership: Owns the framebuffer, touch fd, backlight, session, LVGL, and UI.
 * Threading: One thread; signals only latch a stop and write the self-pipe.
 * Lifetime: Everything closes before return; the context is static and reused.
 * Related: app/ps_app_internal.h, app/ps_app_sync.h, platform headers.
 */
#include "app/ps_app_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "app/ps_app_bench.h"
#include "app/ps_app_sync.h"
#include "config/ps_cfg.h"
#include "core/ps_time.h"
#include "ps_mock.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"

#define PS_APP_TOUCH_BATCH 32

static ps_app s_app;
static int s_wake_fd = -1;
static volatile sig_atomic_t s_stop_requested = 0;

bool ps_app_stop_requested(void) {
    return s_stop_requested != 0;
}

void ps_app_request_stop(void) {
    ssize_t ignored;
    s_stop_requested = 1;
    if (s_wake_fd >= 0) {
        ignored = write(s_wake_fd, "x", 1);
        (void)ignored;
    }
}

static void model_defaults(ps_app *app);

static void mark_config_dirty(ps_app *app) {
    if (app == NULL || app->bench || app->options.config_path[0] == '\0') {
        return;
    }
    app->config_dirty = true;
    app->config_save_due_ms = ps_now_ms() + PS_APP_CONFIG_SAVE_DEBOUNCE_MS;
}

static void theme_changed(m3e_mode_t mode, uint32_t seed, void *user) {
    ps_app *app = (ps_app *)user;
    if (app == NULL) {
        return;
    }
    /* Keep the authoritative app model and settings in sync with a live UI
     * toggle; otherwise the next status update would revert the palette. */
    app->model.theme = mode;
    app->model.seed = seed ? seed : 0x3B82F6u;
    (void)ps_setting_set_int(&app->options.settings, PS_SET_THEME_MODE,
                             mode == M3E_MODE_LIGHT ? 1 : 0);
    (void)ps_setting_set_color(&app->options.settings, PS_SET_SEED_COLOR, app->model.seed);
    mark_config_dirty(app);
}

static void setting_changed(ps_ui_setting_kind kind, int32_t value, void *user) {
    ps_app *app = (ps_app *)user;
    if (app == NULL) {
        return;
    }
    switch (kind) {
    case PS_UI_SETTING_BACKLIGHT: {
        int32_t level = value < 0 ? 0 : (value > 100 ? 100 : value);
        if (ps_setting_set_int(&app->options.settings, PS_SET_BACKLIGHT, level) != PS_OK) {
            return;
        }
        app->model.backlight = level;
        (void)ps_backlight_set(&app->backlight, level);
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_ROTATION: {
        int32_t rotation = value;
        if (rotation != 0 && rotation != 90 && rotation != 180 && rotation != 270) {
            return;
        }
        if (ps_setting_set_int(&app->options.settings, PS_SET_DISPLAY_ROTATE, rotation) != PS_OK) {
            return;
        }
        app->options.rotation = rotation;
        app->model.rotation = rotation;
        if (ps_fbdev_set_rotation(&app->fb, rotation) && app->display != NULL) {
            lv_display_set_resolution(app->display, app->fb.width, app->fb.height);
        }
        if (app->touch_ready) {
            (void)ps_evdev_set_rotation(&app->touch, rotation);
            ps_evdev_set_screen(&app->touch, app->fb.width, app->fb.height);
        }
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_AUTO_SLEEP: {
        int32_t seconds = value < 0 ? 0 : (value > 3600 ? 3600 : value);
        if (ps_setting_set_int(&app->options.settings, PS_SET_AUTO_SLEEP, seconds) != PS_OK) {
            return;
        }
        app->model.auto_sleep = seconds;
        ps_power_set_auto_sleep(&app->power, seconds);
        mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_MOTION_LEVEL: {
        int32_t level = value < 0 ? 0 : (value > 2 ? 2 : value);
        if (ps_setting_set_int(&app->options.settings, PS_SET_MOTION_LEVEL, level) != PS_OK) {
            return;
        }
        app->model.motion_level = level;
        mark_config_dirty(app);
        break;
    }
    default:
        break;
    }
}

void ps_app_config_tick(ps_app *app, int64_t now) {
    if (app == NULL || !app->config_dirty || app->bench || app->options.config_path[0] == '\0') {
        return;
    }
    if (now < app->config_save_due_ms) {
        return;
    }
    if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
        app->config_dirty = false;
    } else {
        app->config_save_due_ms = now + 2000;
    }
}

static void model_apply_identity(ps_app *app) {
    int32_t theme = ps_setting_get_int(&app->options.settings, PS_SET_THEME_MODE);
    app->model.theme = theme == 1 ? M3E_MODE_LIGHT : M3E_MODE_DARK;
    app->model.seed = ps_setting_get_color(&app->options.settings, PS_SET_SEED_COLOR);
    app->model.rotation = app->options.rotation;
    app->model.backlight = ps_setting_get_int(&app->options.settings, PS_SET_BACKLIGHT);
    app->model.auto_sleep = ps_setting_get_int(&app->options.settings, PS_SET_AUTO_SLEEP);
    app->model.motion_level = ps_setting_get_int(&app->options.settings, PS_SET_MOTION_LEVEL);
    app->model.link_state = PS_LINK_DISCONNECTED;
    app->model.active_screen = 0;
}

static void model_defaults(ps_app *app) {
    memset(&app->model, 0, sizeof(app->model));
    model_apply_identity(app);
}

static void touch_enqueue(ps_app *app, const ps_touch_event *event) {
    ps_app_touch_sample *slot;
    if (app->touch_count == PS_APP_TOUCH_QUEUE) {
        app->touch_head = (uint8_t)((app->touch_head + 1) % PS_APP_TOUCH_QUEUE);
        app->touch_count--;
    }
    slot = &app->touch_queue[app->touch_tail];
    slot->pressed = event->pressed;
    slot->x = event->x;
    slot->y = event->y;
    app->touch_tail = (uint8_t)((app->touch_tail + 1) % PS_APP_TOUCH_QUEUE);
    app->touch_count++;
}

void ps_app_touch_disable(ps_app *app) {
    ps_evdev_close(&app->touch);
    app->touch_ready = false;
    app->touch_last.pressed = false;
    app->touch_down = false;
    app->last_touch_ms = ps_now_ms() - PS_APP_TOUCH_ACTIVE_MS;
    app->touch_count = 0;
    app->touch_head = 0;
    app->touch_tail = 0;
}

void ps_app_touch_drain(ps_app *app) {
    int loops;
    for (loops = 0; loops < PS_APP_TOUCH_BATCH; loops++) {
        ps_touch_event event;
        int64_t now;
        int got = ps_evdev_read(&app->touch, &event);
        if (got < 0) {
            ps_app_touch_disable(app);
            return;
        }
        if (got == 0) {
            return;
        }
        now = ps_now_ms();
        app->last_touch_ms = now;
        app->touch_down = event.pressed;
        if (!ps_power_touch(&app->power, &app->backlight, event.pressed, now)) {
            app->touch_count = 0;
            app->touch_head = 0;
            app->touch_tail = 0;
            app->touch_last.pressed = false;
            continue;
        }
        touch_enqueue(app, &event);
    }
}

static bool open_pipe(ps_app *app) {
    if (pipe(app->wake_fds) != 0) {
        return false;
    }
    if (fcntl(app->wake_fds[0], F_SETFL, O_NONBLOCK) != 0 ||
        fcntl(app->wake_fds[1], F_SETFL, O_NONBLOCK) != 0 ||
        fcntl(app->wake_fds[0], F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(app->wake_fds[1], F_SETFD, FD_CLOEXEC) != 0) {
        close(app->wake_fds[0]);
        close(app->wake_fds[1]);
        app->wake_fds[0] = -1;
        app->wake_fds[1] = -1;
        return false;
    }
    s_wake_fd = app->wake_fds[1];
    return true;
}

static void close_pipe(ps_app *app) {
    if (app->wake_fds[0] >= 0) {
        close(app->wake_fds[0]);
    }
    if (app->wake_fds[1] >= 0) {
        close(app->wake_fds[1]);
    }
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
    s_wake_fd = -1;
}

ps_err_t ps_app_run(const ps_app_options *options) {
    ps_app *app = &s_app;
    ps_err_t result = PS_OK;
    bool lv_ready = false;
    if (options == NULL) {
        return PS_ERR_INVALID;
    }
    memset(app, 0, sizeof(*app));
    app->fb.fd = -1;
    app->touch.fd = -1;
    app->backlight.fd = -1;
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
    app->files.job.fd = -1;
#if PS_TIER_ID >= 3
    app->spools.job.fd = -1;
#endif
#if PS_TIER_ID >= 4
    app->updates.job.fd = -1;
#endif
    app->console_job.fd = -1;
    app->kinematics_job.fd = -1;
    app->options = *options;
    app->bench = options->bench_seconds > 0;
    s_stop_requested = 0;
    if (!open_pipe(app)) {
        return PS_ERR_IO;
    }
    if (app->bench) {
        int32_t rotation = options->rotation;
        int32_t phys_w = (rotation == 90 || rotation == 270) ? options->height : options->width;
        int32_t phys_h = (rotation == 90 || rotation == 270) ? options->width : options->height;
        result = ps_fbdev_open_memory_ex(&app->fb, phys_w, phys_h, 16, rotation);
    } else {
        result = ps_fbdev_open(&app->fb, options->fb_path, options->rotation);
    }
    if (result != PS_OK) {
        fprintf(stderr, "picoscreen: framebuffer unavailable: %s\n", ps_err_name(result));
        close_pipe(app);
        return result;
    }
    if (!app->bench) {
        result = ps_evdev_open(&app->touch, options->touch_path, options->rotation);
        if (result == PS_OK) {
            app->touch_ready = true;
            ps_evdev_set_screen(&app->touch, app->fb.width, app->fb.height);
        } else {
            fprintf(stderr, "picoscreen: touch unavailable: %s\n", ps_err_name(result));
            result = PS_OK;
        }
        if (ps_backlight_open(&app->backlight, NULL,
                              ps_setting_get_int(&options->settings, PS_SET_BACKLIGHT)) != PS_OK) {
            fprintf(stderr, "picoscreen: backlight unavailable; continuing without dimming\n");
        }
    }
    ps_power_init(&app->power,
                  app->bench ? 0 : ps_setting_get_int(&options->settings, PS_SET_AUTO_SLEEP),
                  ps_setting_get_int(&options->settings, PS_SET_DIM_LEVEL));

    lv_init();
    lv_ready = true;
    result = ps_app_display_init(app);
    if (result != PS_OK) {
        fprintf(stderr, "picoscreen: display init failed: %s\n", ps_err_name(result));
        goto cleanup;
    }
    if (app->touch_ready) {
        ps_app_indev_init(app);
    }
    model_defaults(app);
    if (app->bench) {
        ps_mock_fill(&app->model, false, true);
        model_apply_identity(app);
    }
    if (options->url[0] != '\0' && (!app->bench || ps_app_loopback_url(options->url))) {
        if (ps_app_session_open(app) != PS_OK) {
            fprintf(stderr, "picoscreen: unsupported Moonraker URL; continuing offline\n");
        }
    } else {
        ps_ui_intent_set_control(false);
    }
    ps_app_files_init(&app->files, options, !app->bench);
#if PS_TIER_ID >= 3
    ps_app_spools_init(&app->spools, options, !app->bench);
#endif
#if PS_TIER_ID >= 4
    ps_app_updates_init(&app->updates, options, !app->bench);
#endif
#if PS_TIER_ID >= 5
    ps_diag_init(&app->diag);
    app->next_diag_ms = 0;
#endif
    ps_ui_set_layout_path(options->layout_path);
    ps_ui_init();
    ps_ui_set_theme_observer(theme_changed, app);
    ps_ui_set_setting_observer(setting_changed, app);
    ps_ui_build(lv_screen_active(), &app->model);
    lv_refr_now(app->display);
    ps_app_display_power(app);
    app->started_ms = ps_now_ms();
    app->last_touch_ms = app->started_ms;
    if (app->bench) {
        app->deadline_ms = app->started_ms + (int64_t)options->bench_seconds * 1000;
    }
    result = ps_app_loop(app);
    if (app->bench) {
        ps_app_bench_report(options->bench_seconds, app->fb.width, app->fb.height, app->flushes,
                            ps_now_ms() - app->started_ms);
    }

cleanup:
    if (app->config_dirty && !app->bench && app->options.config_path[0] != '\0') {
        if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
            app->config_dirty = false;
        }
    }
    ps_app_files_close(&app->files);
#if PS_TIER_ID >= 3
    ps_app_spools_close(&app->spools);
#endif
#if PS_TIER_ID >= 4
    ps_app_updates_close(&app->updates);
#endif
    ps_http_async_abort(&app->console_job);
    ps_http_async_abort(&app->kinematics_job);
    if (app->session_ready) {
        ps_session_shutdown(&app->session);
    }
    if (lv_ready) {
        lv_deinit();
    }
    ps_app_display_free(app);
    ps_evdev_close(&app->touch);
    ps_backlight_close(&app->backlight);
    ps_fbdev_close(&app->fb);
    close_pipe(app);
    return result;
}
