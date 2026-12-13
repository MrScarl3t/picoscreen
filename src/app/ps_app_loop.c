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
#include <string.h>
#include <unistd.h>

#include "app/ps_app_sync.h"
#include "core/ps_time.h"
#include "ui/ps_ui.h"

#define PS_APP_IDLE_MAX_MS 100

static void wake_drain(ps_app *app) {
    char buffer[32];
    while (read(app->wake_fds[0], buffer, sizeof(buffer)) > 0) {
    }
}

static int poll_timeout(uint32_t idle_ms) {
    return idle_ms > PS_APP_IDLE_MAX_MS ? PS_APP_IDLE_MAX_MS : (int)idle_ms;
}

static int files_timeout(const ps_app *app, int timeout, int64_t now) {
    int64_t deadline = ps_app_files_deadline(&app->files);
#if PS_TIER_ID >= 3
    int64_t spools = ps_app_spools_deadline(&app->spools);
    if (spools > 0 && (deadline <= 0 || spools < deadline)) {
        deadline = spools;
    }
#endif
#if PS_TIER_ID >= 4
    int64_t updates = ps_app_updates_deadline(&app->updates);
    if (updates > 0 && (deadline <= 0 || updates < deadline)) {
        deadline = updates;
    }
#endif
    if (deadline > 0 && deadline - now < timeout) {
        return deadline > now ? (int)(deadline - now) : 0;
    }
    return timeout;
}

static void sync_ui(ps_app *app) {
    bool ui_changed = false;
    bool tier_changed = false;
    const ps_session_status *status = ps_session_status_get(&app->session);
    bool live = status != NULL && status->state == PS_SESSION_LIVE;
    int64_t now = ps_now_ms();
    if (app->session_ready && ps_app_model_sync(&app->model, &app->session, now, &app->sequence,
                                                &app->link_seen, &app->stale_seen)) {
        ui_changed = true;
        (void)ps_app_files_reapply(&app->files, &app->model);
    }
#if PS_TIER_ID >= 3
    if (app->session_ready && ps_app_spools_step(&app->spools, live, now, &app->model.spools)) {
        tier_changed = true;
    }
#endif
#if PS_TIER_ID >= 4
    if (app->session_ready &&
        ps_app_updates_step(&app->updates, live, now, &app->model.updates, &app->model.power)) {
        tier_changed = true;
    }
#endif
#if PS_TIER_ID >= 5
    if (now >= app->next_diag_ms) {
        ps_diag_inputs inputs;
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
        if (app->model.active_screen == 3) {
            ps_ui_set_model(&app->model);
            ps_ui_rebuild();
            return;
        }
    }
#endif
    if (ps_app_files_step(&app->files, &app->model, live, now)) {
        ps_ui_set_model(&app->model);
        ps_ui_rebuild();
    } else if (tier_changed) {
        ps_ui_set_model(&app->model);
        ps_ui_rebuild();
    } else if (ui_changed) {
        ps_ui_set_model(&app->model);
        ps_ui_apply();
    }
}

ps_err_t ps_app_loop(ps_app *app) {
    bool running = true;
    while (running) {
        struct pollfd fds[8];
        nfds_t count = 0;
        int32_t touch_index = -1;
        int32_t wake_index;
        int ready;
        uint32_t idle;
        int64_t now = ps_now_ms();
        if (app->deadline_ms > 0 && now >= app->deadline_ms) {
            break;
        }
        if (ps_app_stop_requested()) {
            break;
        }
        idle = lv_timer_handler();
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
#if PS_TIER_ID >= 3
        if (ps_app_spools_fd(&app->spools) >= 0) {
            fds[count].fd = ps_app_spools_fd(&app->spools);
            fds[count].events = ps_app_spools_events(&app->spools);
            count++;
        }
#endif
#if PS_TIER_ID >= 4
        if (ps_app_updates_fd(&app->updates) >= 0) {
            fds[count].fd = ps_app_updates_fd(&app->updates);
            fds[count].events = ps_app_updates_events(&app->updates);
            count++;
        }
#endif
        fds[count].fd = app->wake_fds[0];
        fds[count].events = POLLIN;
        wake_index = (int32_t)count++;
        ready = poll(fds, count, files_timeout(app, poll_timeout(idle), now));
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
                    ps_app_touch_drain(app);
                }
            }
        }
        sync_ui(app);
        ps_power_step(&app->power, &app->backlight, ps_now_ms());
        ps_app_display_power(app);
    }
    return PS_OK;
}
