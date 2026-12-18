/*
 * Purpose: Multiplexes touch, Moonraker, HTTP fetch, and timer wakeups in poll().
 * Ownership: Operates on the caller's ps_app; owns no resources.
 * Threading: Single-threaded; SIGINT/SIGTERM only set a latch and self-pipe byte.
 * Lifetime: Runs until the bench deadline, stop request, or poll failure.
 * Related: app/ps_app_internal.h, net/ps_http_async.h, ui/ps_ui.h.
 */
#include "app/ps_app_internal.h"

#include <errno.h>
#include <poll.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>

#include "app/ps_app_sync.h"
#include "core/ps_time.h"
#include "ui/ps_ui.h"
#include "ui/screens_ids.h"

#define PS_CONSOLE_STORE_PATH "/server/gcode_store?count=40"
#define PS_CONSOLE_STORE_MS 900
#define PS_CONSOLE_STORE_RETRY_MS 15000
#define PS_KINEMATICS_PATH_COUNT 2
#define PS_CAL_CFG_PATH_COUNT 4
#define PS_USB_MOUNT_POLL_MS 1000
#define PS_HASH_OFFSET 1469598103934665603ULL
#define PS_HASH_PRIME 1099511628211ULL

static const char *const k_kinematics_paths[PS_KINEMATICS_PATH_COUNT] = {
    "/server/files/config/klipper-readonly/machine.cfg", "/server/files/config/printer.cfg"};
static const char *const k_calibration_paths[PS_CAL_CFG_PATH_COUNT] = {
    "/server/files/config/klipper-readonly/machine.cfg",
    "/server/files/config/custom/base_settings.cfg", "/server/files/config/custom/probe_speed.cfg",
    "/server/files/config/printer.cfg"};

static void wake_drain(ps_app *app) {
    char buffer[32];
    while (read(app->wake_fds[0], buffer, sizeof(buffer)) > 0) {
    }
}

void ps_app_seed_console(ps_app *app, bool live, int64_t now) {
    ps_http_timeouts timeouts;
    if (!live) {
        app->console_seeded = false;
        ps_http_async_abort(&app->console_job);
        return;
    }
    if (ps_http_async_active(&app->console_job)) {
        if (!ps_http_async_step(&app->console_job, &app->startup_resp)) {
            return;
        }
        if (ps_http_async_error(&app->console_job) == PS_OK && app->startup_resp.body_length > 0) {
            ps_session_seed_gcode_store(&app->session, app->startup_resp.body,
                                        app->startup_resp.body_length);
            app->console_seeded = true;
        } else {
            app->console_retry_ms = now + PS_CONSOLE_STORE_RETRY_MS;
        }
        ps_http_async_abort(&app->console_job);
        return;
    }
    if (app->console_seeded || now < app->console_retry_ms) {
        return;
    }
    if (app->session.console_count > 0) {
        app->console_seeded = true;
        return;
    }
    ps_http_timeouts_default(&timeouts);
    timeouts.total_ms = PS_CONSOLE_STORE_MS;
    if (ps_http_async_begin(&app->console_job, &app->session.url, PS_CONSOLE_STORE_PATH,
                            app->session.token, &timeouts) != PS_OK) {
        app->console_retry_ms = now + PS_CONSOLE_STORE_RETRY_MS;
    }
}

static void kinematics_advance(ps_app *app, int64_t now) {
    app->kinematics_path++;
    if (app->kinematics_path >= PS_KINEMATICS_PATH_COUNT) {
        app->kinematics_path = 0;
        app->kinematics_retry_ms = now + PS_CONSOLE_STORE_RETRY_MS;
    }
}

bool ps_app_seed_kinematics(ps_app *app, bool live, int64_t now) {
    ps_http_timeouts timeouts;
    if (!live) {
        app->kinematics_seeded = false;
        app->kinematics_path = 0;
        ps_http_async_abort(&app->kinematics_job);
        return false;
    }
    if (ps_http_async_active(&app->kinematics_job)) {
        if (!ps_http_async_step(&app->kinematics_job, &app->startup_resp)) {
            return false;
        }
        if (ps_http_async_error(&app->kinematics_job) == PS_OK &&
            app->startup_resp.body_length > 0) {
            ps_session_set_kinematics(&app->session, app->startup_resp.body,
                                      app->startup_resp.body_length);
        }
        if (app->session.kinematics[0] != '\0') {
            app->kinematics_seeded = true;
        } else {
            kinematics_advance(app, now);
        }
        return true;
    }
    if (app->kinematics_seeded || app->session.kinematics[0] != '\0' ||
        now < app->kinematics_retry_ms) {
        return false;
    }
    if (app->kinematics_path >= PS_KINEMATICS_PATH_COUNT) {
        app->kinematics_path = 0;
    }
    ps_http_timeouts_default(&timeouts);
    timeouts.total_ms = PS_CONSOLE_STORE_MS;
    if (ps_http_async_begin(&app->kinematics_job, &app->session.url,
                            k_kinematics_paths[app->kinematics_path], app->session.token,
                            &timeouts) != PS_OK) {
        kinematics_advance(app, now);
    }
    return false;
}

static void calibration_advance(ps_app *app, int64_t now) {
    const ps_calibration *cal;
    app->calibration_path++;
    if (app->calibration_path < PS_CAL_CFG_PATH_COUNT) {
        return;
    }
    app->calibration_path = 0;
    cal = ps_session_calibration_get(&app->session);
    if (cal != NULL && cal->seen) {
        app->calibration_seeded = true;
        app->calibration_retry_ms = 0;
    } else {
        app->calibration_retry_ms = now + PS_CONSOLE_STORE_RETRY_MS;
    }
}

static bool calibration_finish(ps_app *app, const ps_http_async *job, int64_t now) {
    bool updated = ps_http_async_error(job) == PS_OK && app->startup_resp.body_length > 0;
    if (updated) {
        ps_session_apply_calibration_cfg(&app->session, app->startup_resp.body,
                                         app->startup_resp.body_length);
    }
    calibration_advance(app, now);
    return updated;
}

bool ps_app_seed_calibration(ps_app *app, bool live, int64_t now) {
    ps_http_timeouts timeouts;
    if (!live) {
        app->calibration_seeded = false;
        app->calibration_path = 0;
        ps_http_async_abort(&app->calibration_job);
        return false;
    }
    if (ps_http_async_active(&app->calibration_job)) {
        if (!ps_http_async_step(&app->calibration_job, &app->startup_resp)) {
            return false;
        }
        return calibration_finish(app, &app->calibration_job, now);
    }
    if (app->calibration_seeded || now < app->calibration_retry_ms) {
        return false;
    }
    if (app->calibration_path >= PS_CAL_CFG_PATH_COUNT) {
        app->calibration_path = 0;
    }
    if (app->calibration_path == 0) {
        ps_session_calibration_reset_cfg(&app->session);
    }
    ps_http_timeouts_default(&timeouts);
    timeouts.total_ms = PS_CONSOLE_STORE_MS;
    if (ps_http_async_begin(&app->calibration_job, &app->session.url,
                            k_calibration_paths[app->calibration_path], app->session.token,
                            &timeouts) != PS_OK) {
        calibration_advance(app, now);
    }
    return false;
}

bool ps_app_seed_config(ps_app *app, bool live, int64_t now) {
    if (!live)
        app->calibration_shares_job = false;

    /* Only join a request at launch, when both readers need this exact path. */
    if (live && !app->calibration_shares_job && !app->calibration_seeded &&
        now >= app->calibration_retry_ms && !ps_http_async_active(&app->calibration_job) &&
        !ps_http_async_active(&app->kinematics_job) && !app->kinematics_seeded &&
        app->session.kinematics[0] == '\0' && now >= app->kinematics_retry_ms &&
        app->kinematics_path < PS_KINEMATICS_PATH_COUNT &&
        app->calibration_path < PS_CAL_CFG_PATH_COUNT &&
        strcmp(k_kinematics_paths[app->kinematics_path],
               k_calibration_paths[app->calibration_path]) == 0) {
        app->calibration_shares_job = true;
        if (app->calibration_path == 0)
            ps_session_calibration_reset_cfg(&app->session);
    }

    bool finished = ps_app_seed_kinematics(app, live, now);
    if (app->calibration_shares_job) {
        if (ps_http_async_active(&app->kinematics_job))
            return false;
        app->calibration_shares_job = false;
        if (finished)
            return calibration_finish(app, &app->kinematics_job, now);
    }
    return ps_app_seed_calibration(app, live, now);
}

static uint64_t model_fingerprint(ps_ui_model *model) {
    uint64_t sequence = model->snap.sequence;
    int64_t updated = model->snap.updated_monotonic_ms;
    const uint8_t *bytes = (const uint8_t *)model;
    uint64_t hash = PS_HASH_OFFSET;
    size_t index;
    /* Sequence/timestamp change on every status frame even when values repeat. */
    model->snap.sequence = 0;
    model->snap.updated_monotonic_ms = 0;
    for (index = 0; index < sizeof(*model); index++) {
        hash ^= bytes[index];
        hash *= PS_HASH_PRIME;
    }
    model->snap.sequence = sequence;
    model->snap.updated_monotonic_ms = updated;
    return hash;
}

static void apply_ui_model(ps_app *app, bool refresh, uint64_t hash) {
    ps_ui_set_model(&app->model);
    app->ui_model_hash = hash;
    app->ui_model_hash_valid = true;
    if (refresh) {
        ps_ui_refresh_screen();
    }
}

static void sync_ui(ps_app *app) {
    bool ui_changed = false;
    bool refresh_screen = false;
    const ps_session_status *status = ps_session_status_get(&app->session);
    bool live = status != NULL && status->state == PS_SESSION_LIVE;
    int64_t now = ps_now_ms();
    ps_app_seed_console(app, live, now);
    if (ps_app_seed_config(app, live, now)) {
        const ps_calibration *live_cal = ps_session_calibration_get(&app->session);
        if (live_cal != NULL && live_cal->seen) {
            app->model.cal = *live_cal;
        }
        ui_changed = true;
        refresh_screen = true;
    }
    if (app->session_ready && ps_app_model_sync(&app->model, &app->session, now, &app->sequence,
                                                &app->link_seen, &app->stale_seen)) {
        ui_changed = true;
        (void)ps_app_files_reapply(&app->files, &app->model);
        (void)ps_app_usb_reapply(&app->usb, &app->model);
    }
    ps_app_caps_persist(app, live);
    if (app->session_ready) {
        uint32_t dirty = ps_session_take_dirty(&app->session);
        if (dirty != 0)
            ps_app_files_note_dirty(&app->files, dirty);
    }
    if (now >= app->next_usb_poll_ms) {
        app->next_usb_poll_ms = now + PS_USB_MOUNT_POLL_MS;
        if (ps_usb_mount_poll(&app->usb_mount)) {
            bool changed = app->model.usb_present != app->usb_mount.present ||
                           strcmp(app->model.usb_mount, app->usb_mount.mount) != 0;
            app->model.usb_present = app->usb_mount.present;
            snprintf(app->model.usb_mount, sizeof(app->model.usb_mount), "%s",
                     app->usb_mount.mount);
            if (!app->usb_mount.present) {
                memset(app->model.usb_files, 0, sizeof(app->model.usb_files));
                app->model.usb_file_count = 0;
            }
            if (changed) {
                app->usb.next_list_ms = 0;
                ui_changed = true;
                refresh_screen = true;
            }
        }
    }
#if PS_TIER_ID >= 3
    if (app->session_ready && ps_app_spools_step(&app->spools, live, now, &app->model.spools)) {
        ui_changed = true;
        refresh_screen = true;
    }
#endif
#if PS_TIER_ID >= 3
    if (app->session_ready &&
        ps_app_updates_step(&app->updates, live, now, &app->model.updates, &app->model.power)) {
        app->model.update_pending = ps_updates_pending(&app->model.updates);
        ui_changed = true;
        refresh_screen = true;
    }
#endif
    if (now >= app->next_diag_ms) {
        ps_diag_inputs inputs;
        ps_diag previous = app->model.diag;
        memset(&inputs, 0, sizeof(inputs));
        inputs.flush_count = app->flushes;
        inputs.elapsed_ms = (uint64_t)(now - app->started_ms);
        if (status != NULL) {
            inputs.ws_reconnects = status->reconnect_count;
            inputs.ws_rtt_ms = status->last_rtt_ms;
            inputs.ws_messages = (uint32_t)status->sequence;
        }
        ps_diag_sample(&app->diag, &inputs);
        app->model.diag = app->diag;
        app->next_diag_ms = now + 3000;
        if (memcmp(&previous, &app->model.diag, sizeof(previous)) != 0) {
            const ps_ui_model *ui_model = ps_ui_model_get();
            ui_changed = true;
            if (ui_model != NULL && (ui_model->active_screen == PS_SCREEN_ID_system
#if !PS_OEM_LOCK_DEV
                                     || ui_model->active_screen == PS_SCREEN_ID_dev
#endif
                                     )) {
                refresh_screen = true;
            }
        }
    }
    if (ps_app_files_step(&app->files, &app->model, live, now)) {
        ui_changed = true;
        refresh_screen = true;
    }
    if (ps_app_usb_step(&app->usb, &app->model, live, now)) {
        ui_changed = true;
        refresh_screen = true;
    }
    if (ui_changed || refresh_screen) {
        uint64_t hash = model_fingerprint(&app->model);
        bool changed = !app->ui_model_hash_valid || hash != app->ui_model_hash;
        if (changed || refresh_screen) {
            apply_ui_model(app, refresh_screen, hash);
        }
    }
}

ps_err_t ps_app_loop(ps_app *app) {
    bool running = true;
    while (running) {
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
                running = false;
            }
            if (touch_index >= 0) {
                short revents = fds[touch_index].revents;
                if ((revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                    ps_app_touch_disable(app);
                } else if ((revents & POLLIN) != 0) {
                    ps_app_touch_poll(app);
                    if (!dark) {
                        (void)lv_timer_handler();
                    }
                }
            }
        }
        sync_ui(app);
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
                    app->ui_model_hash = model_fingerprint(&app->model);
                    app->ui_model_hash_valid = true;
                }
            }
            ps_power_step(&app->power, &app->backlight, step_now);
        }
        ps_app_display_power(app);
    }
    return PS_OK;
}
