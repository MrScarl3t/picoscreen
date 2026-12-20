/*
 * Purpose: Multiplexes touch, Moonraker, HTTP fetch, and timer wakeups in poll().
 * Ownership: Operates on the caller's ps_app; owns no resources.
 * Threading: Single-threaded; SIGINT/SIGTERM only set a latch and self-pipe byte.
 * Lifetime: Runs until the bench deadline, stop request, or poll failure.
 * Related: app/ps_app_internal.h, net/ps_http_async.h, ui/ps_ui.h.
 */
#include "app/ps_app_loop_internal.h"

#include <errno.h>
#include <poll.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>

#include "core/ps_time.h"
#include "ui/ps_ui.h"

static void wake_drain(ps_app *app) {
    char buffer[32];
    while (read(app->wake_fds[0], buffer, sizeof(buffer)) > 0) {
    }
}

ps_err_t ps_app_loop(ps_app *app) {
    for (;;) {
        struct pollfd fds[12];
        nfds_t count = 0;
        int32_t touch_index = -1;
        int32_t wake_index;
        int ready;
        bool dark;
        int timeout;
        int64_t now = ps_now_ms();
        if (app->deadline_ms > 0 && now >= app->deadline_ms) {
            break;
        }
        if (ps_app_stop_requested()) {
            break;
        }
        if (!app->bench && !app->touch_ready && now >= app->touch_retry_ms) {
            app->touch_retry_ms = now + 2000;
            if (ps_evdev_open(&app->touch, app->options.touch_path, app->options.rotation) ==
                PS_OK) {
                app->touch_ready = true;
                ps_evdev_set_screen(&app->touch, app->fb.width, app->fb.height);
                ps_app_touch_apply_calibration(app, false);
            }
        }
        dark = ps_app_display_dark(app);
        if (ps_app_loop_timers_enabled(dark)) {
            timeout = ps_app_poll_timeout(app, dark, lv_timer_handler(), ps_now_ms());
        } else {
            timeout = ps_app_poll_timeout(app, dark, 0, ps_now_ms());
        }
        {
            int64_t usb_deadline = ps_app_usb_deadline(&app->usb);
            if (usb_deadline > 0) {
                int64_t remaining = usb_deadline > now ? usb_deadline - now : 0;
                if (timeout < 0 || remaining < (int64_t)timeout) {
                    timeout = remaining > INT32_MAX ? INT32_MAX : (int)remaining;
                }
            }
        }
        if (app->touch_ready && app->touch.fd >= 0) {
            fds[count].fd = app->touch.fd;
            fds[count].events = POLLIN;
            touch_index = (int32_t)count++;
        }
        if (app->session_ready && app->session.ws.fd >= 0) {
            fds[count].fd = app->session.ws.fd;
            fds[count].events = POLLIN;
            if (app->session.ws.state == PS_WS_CONNECTING ||
                (app->session.ws.state == PS_WS_HANDSHAKING && !app->session.ws.read_stage) ||
                ps_ws_tx_pending(&app->session.ws)) {
                fds[count].events |= POLLOUT;
            }
            count++;
        }
        if (ps_app_files_fd(&app->files) >= 0) {
            fds[count].fd = ps_app_files_fd(&app->files);
            fds[count].events = ps_app_files_events(&app->files);
            count++;
        }
        if (ps_app_usb_fd(&app->usb) >= 0) {
            fds[count].fd = ps_app_usb_fd(&app->usb);
            fds[count].events = ps_app_usb_events(&app->usb);
            count++;
        }
#if PS_TIER_ID >= 3
        if (ps_app_spools_fd(&app->spools) >= 0) {
            fds[count].fd = ps_app_spools_fd(&app->spools);
            fds[count].events = ps_app_spools_events(&app->spools);
            count++;
        }
#endif
#if PS_TIER_ID >= 3
        if (ps_app_updates_fd(&app->updates) >= 0) {
            fds[count].fd = ps_app_updates_fd(&app->updates);
            fds[count].events = ps_app_updates_events(&app->updates);
            count++;
        }
        int check_fd = ps_app_self_update_fd(app->updates.check);
        if (check_fd >= 0) {
            fds[count++] = (struct pollfd){.fd = check_fd, .events = POLLIN};
        }
        int install_fd = ps_app_update_flow_fd(app->update_install);
        if (install_fd >= 0) {
            fds[count].fd = install_fd;
            fds[count].events = ps_app_update_flow_events(app->update_install);
            count++;
        }
#endif
        if (ps_http_async_active(&app->console_job) && app->console_job.fd >= 0) {
            fds[count].fd = app->console_job.fd;
            fds[count].events = ps_http_async_events(&app->console_job);
            count++;
        }
        if (ps_http_async_active(&app->kinematics_job) && app->kinematics_job.fd >= 0) {
            fds[count].fd = app->kinematics_job.fd;
            fds[count].events = ps_http_async_events(&app->kinematics_job);
            count++;
        }
        if (ps_http_async_active(&app->calibration_job) && app->calibration_job.fd >= 0) {
            fds[count].fd = app->calibration_job.fd;
            fds[count].events = ps_http_async_events(&app->calibration_job);
            count++;
        }
        fds[count].fd = app->wake_fds[0];
        fds[count].events = POLLIN;
        wake_index = (int32_t)count++;
        ready = poll(fds, count, timeout);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            return PS_ERR_IO;
        }
        if (ready > 0) {
            if ((fds[wake_index].revents & POLLIN) != 0) {
                wake_drain(app);
                break;
            }
            if (touch_index >= 0) {
                short revents = fds[touch_index].revents;
                if ((revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                    ps_app_touch_disable(app);
                    if (app->indev != NULL) {
                        lv_indev_read(app->indev);
                    }
                } else if ((revents & POLLIN) != 0) {
                    ps_app_touch_poll(app);
                    if (!dark) {
                        (void)lv_timer_handler();
                    }
                }
            }
        }
        ps_app_loop_sync_ui(app);
        {
            int64_t step_now = ps_now_ms();
            bool keep_awake = !app->bench && ((ps_print_state_is_active(app->model.snap.state) &&
                                               !app->model.sleep_during_print) ||
                                              app->model.ambient_mode == 0);
            if (keep_awake) {
                app->power.last_activity_ms = step_now;
                if (app->power.state != PS_POWER_AWAKE) {
                    ps_power_wake(&app->power, &app->backlight, step_now);
                }
            }
            {
                bool pending = app->ui_refresh_pending;
                ps_app_config_tick(app, step_now);
                if (pending && !app->ui_refresh_pending) {
                    app->ui_model_hash = ps_app_loop_model_fingerprint(&app->model);
                    app->ui_model_hash_valid = true;
                }
            }
            ps_power_step(&app->power, &app->backlight, step_now);
        }
        ps_app_display_power(app);
    }
    return PS_OK;
}
