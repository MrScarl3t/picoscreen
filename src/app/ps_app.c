/*
 * Purpose: Runs the production single-threaded poll() loop for PicoScreen.
 * Ownership: Owns the framebuffer, touch fd, backlight, session, LVGL, and UI.
 * Threading: One thread; signals only latch a stop and write the self-pipe.
 * Lifetime: Everything closes before return; the context is static and reused.
 * Related: app/ps_app_internal.h, app/ps_app_sync.h, platform headers.
 */
#include "app/ps_app_runtime_internal.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

#include "app/ps_app_bench.h"
#include "config/ps_cfg.h"
#include "config/ps_policy.h"
#include "config/ps_printers.h"
#include "core/ps_time.h"
#include "platform/ps_net_wifi.h"
#include "ps_mock.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_wizard.h"

static ps_app s_app;
static volatile sig_atomic_t s_wake_fd = -1;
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
    s_wake_fd = -1;
    if (app->wake_fds[0] >= 0) {
        close(app->wake_fds[0]);
    }
    if (app->wake_fds[1] >= 0) {
        close(app->wake_fds[1]);
    }
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
}

ps_err_t ps_app_run(const ps_app_options *options) {
    ps_app *app = &s_app;
    ps_err_t result = PS_OK;
    bool lv_ready = false;
    if (options == NULL) {
        return PS_ERR_INVALID;
    }
    {
        ps_err_t policy_result = options->policy_path[0] != '\0'
                                     ? ps_policy_load(options->policy_path)
                                     : ps_policy_load_default(options->config_path);
        if (policy_result != PS_OK) {
            fprintf(stderr, "picoscreen: policy unavailable (%s); using unlocked defaults\n",
                    ps_err_name(policy_result));
        }
    }
    ps_app_reset_runtime(app);
    app->options = *options;
    app->bench = options->bench_seconds > 0;
    s_stop_requested = 0;
    if (!open_pipe(app)) {
        return PS_ERR_IO;
    }
    if (!app->bench) {
        if (ps_app_device_prepare(app)) {
            ps_app_mark_config_dirty(app);
        }
    }
    if (app->bench) {
        int32_t rotation = app->options.rotation;
        int32_t phys_w =
            (rotation == 90 || rotation == 270) ? app->options.height : app->options.width;
        int32_t phys_h =
            (rotation == 90 || rotation == 270) ? app->options.width : app->options.height;
        result = ps_fbdev_open_memory_ex(&app->fb, phys_w, phys_h, 16, rotation);
    } else {
        result = ps_fbdev_open(&app->fb, app->options.fb_path, app->options.rotation);
    }
    if (result != PS_OK) {
        fprintf(stderr, "picoscreen: framebuffer unavailable: %s\n", ps_err_name(result));
        close_pipe(app);
        return result;
    }
    if (!app->bench) {
        result = ps_evdev_open(&app->touch, app->options.touch_path, app->options.rotation);
        if (result == PS_OK) {
            app->touch_ready = true;
            ps_evdev_set_screen(&app->touch, app->fb.width, app->fb.height);
            ps_app_touch_apply_calibration(app, false);
        } else {
            fprintf(stderr, "picoscreen: touch unavailable: %s\n", ps_err_name(result));
            result = PS_OK;
        }
        {
            const char *backlight_path =
                app->device_cfg.backlight_path[0] != '\0' ? app->device_cfg.backlight_path : NULL;
            if (ps_backlight_open(&app->backlight, backlight_path,
                                  ps_setting_get_int(&app->options.settings, PS_SET_BACKLIGHT)) !=
                PS_OK) {
                fprintf(stderr, "picoscreen: backlight unavailable; continuing without dimming\n");
            }
        }
        ps_app_device_sync(app);
    }
    ps_power_init(&app->power,
                  app->bench ? 0 : ps_setting_get_int(&app->options.settings, PS_SET_AUTO_SLEEP),
                  ps_setting_get_int(&app->options.settings, PS_SET_DIM_LEVEL));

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
    ps_app_model_defaults(app);
    if (options->config_path[0] != '\0') {
        ps_err_t printers_result =
            ps_printers_init(options->config_path, app->options.url, "Moonraker");
        if (printers_result != PS_OK) {
            fprintf(stderr, "picoscreen: printer profiles unavailable: %s\n",
                    ps_err_name(printers_result));
        }
    }
    if (!app->bench) {
        ps_app_caps_apply_model(app);
    }
    if (app->bench) {
        ps_mock_fill(&app->model, false, true);
        ps_app_model_apply_identity(app);
    }
    if (options->url[0] != '\0' && (!app->bench || ps_app_loopback_url(options->url))) {
        if (ps_app_session_open(app) != PS_OK) {
            fprintf(stderr, "picoscreen: unsupported Moonraker URL; continuing offline\n");
        }
    } else {
        ps_ui_intent_set_control(false);
    }
    if (!app->bench) {
        ps_app_caps_apply_model(app);
    }
    ps_app_files_init(&app->files, options, !app->bench);
    ps_app_usb_init(&app->usb, options, !app->bench);
#if PS_TIER_ID >= 3
    ps_app_spools_init(&app->spools, options, !app->bench);
#endif
#if PS_TIER_ID >= 3
    ps_app_updates_init(&app->updates, options, !app->bench);
    ps_app_updates_copy_check_model(&app->updates, &app->model);
    ps_app_install_copy_model(app);
#endif
    ps_diag_init(&app->diag);
    app->next_diag_ms = 0;
    ps_ui_set_layout_path(options->layout_path);
    ps_ui_init();
    ps_ui_set_panel_diagonal(app->fb.reported_diagonal_tenths);
    ps_ui_set_theme_observer(ps_app_theme_changed, app);
    ps_ui_set_setting_observer(ps_app_setting_changed, app);
    ps_ui_set_action_observer(ps_app_action_requested, app);
    ps_ui_set_cfg_preview_provider(ps_app_cfg_preview_cb, app);
    ps_ui_set_cfg_reset_provider(ps_app_cfg_reset_cb, app);
    ps_ui_set_cfg_io(ps_app_cfg_get_cb, ps_app_cfg_set_cb, app);
    ps_ui_build(lv_screen_active(), &app->model);
    if (!app->bench && ps_policy_allow_wizard() &&
        !ps_setting_get_bool(&app->options.settings, PS_SET_FIRST_RUN_COMPLETE)) {
        (void)ps_wizard_open();
    }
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
    ps_wifi_job_close();
    if (app->config_dirty && !app->bench && app->options.config_path[0] != '\0') {
        if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
            app->config_dirty = false;
        }
    }
    ps_app_files_close(&app->files);
    ps_app_usb_close(&app->usb);
#if PS_TIER_ID >= 3
    ps_app_spools_close(&app->spools);
#endif
#if PS_TIER_ID >= 3
    ps_app_update_flow_close(&app->update_install);
    ps_app_updates_close(&app->updates);
#endif
    ps_http_async_abort(&app->console_job);
    ps_http_async_abort(&app->kinematics_job);
    ps_http_async_abort(&app->calibration_job);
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
