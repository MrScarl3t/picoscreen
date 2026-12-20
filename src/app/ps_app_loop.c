/*
 * Purpose: Multiplexes touch, Moonraker, HTTP fetch, and timer wakeups in poll().
 * Ownership: Operates on the caller's ps_app; owns the optional mount watch.
 * Threading: Single-threaded; SIGINT/SIGTERM only set a latch and self-pipe byte.
 * Lifetime: Runs until the bench deadline, stop request, or poll failure.
 * Related: app/ps_app_internal.h, net/ps_http_async.h, ui/ps_ui.h.
 */
#include "app/ps_app_loop_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stddef.h>
#include <stdlib.h>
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
    ps_err_t result = PS_OK;
    int mounts = app->bench || getenv("PICOSCREEN_USB_MOUNT") != NULL
                     ? -1
                     : open("/proc/self/mounts", O_RDONLY | O_CLOEXEC);
    for (;;) {
        struct pollfd fds[13];
        int32_t mount_index = -1;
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
        if (ps_http_async_active(&app->seed_job) && app->seed_job.fd >= 0) {
            fds[count].fd = app->seed_job.fd;
            fds[count].events = ps_http_async_events(&app->seed_job);
            count++;
        }
        /* Always reserve one position for the shutdown pipe. */
        if (count + 1 >= sizeof(fds) / sizeof(fds[0])) {
            result = PS_ERR_TOO_LARGE;
            break;
        }
        if (mounts >= 0) {
            mount_index = (int32_t)count;
            fds[count++] = (struct pollfd){.fd = mounts, .events = POLLPRI};
        }
        fds[count].fd = app->wake_fds[0];
        fds[count].events = POLLIN;
        wake_index = (int32_t)count++;
        ready = poll(fds, count, timeout);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            result = PS_ERR_IO;
            break;
        }
        if (ready > 0) {
            if ((fds[wake_index].revents & POLLIN) != 0) {
                wake_drain(app);
                break;
            }
            if (mount_index >= 0 && fds[mount_index].revents != 0) {
                /* Linux reports POLLPRI with POLLERR on a mount table change. */
                if (!(fds[mount_index].revents & POLLPRI)) {
                    close(mounts);
                    mounts = -1;
                }
                app->next_usb_poll_ms = 0;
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
                }
            }
        }
        ps_app_loop_sync_ui(app);
        if (mounts >= 0)
            app->next_usb_poll_ms = INT64_MAX;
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
    if (mounts >= 0)
        close(mounts);
    return result;
}
