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
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "app/ps_app_sync.h"
#include "core/ps_time.h"
#include "ui/ps_ui.h"
#include "ui/screens_ids.h"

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

static void remote_state_fill(const ps_app *app, ps_remote_ui_state *state) {
    const ps_ui_model *model = &app->model;
    memset(state, 0, sizeof(*state));
    snprintf(state->state, sizeof(state->state), "%s", ps_print_state_name(model->snap.state));
    snprintf(state->filename, sizeof(state->filename), "%s", model->snap.filename);
    state->progress = model->snap.progress;
    state->elapsed_s = model->snap.print_duration_s;
    state->remaining_s = model->eta_s;
    state->nozzle_actual_c = model->snap.hotend.current_c;
    state->nozzle_target_c = model->snap.hotend.target_c;
    state->bed_actual_c = model->snap.bed.current_c;
    state->bed_target_c = model->snap.bed.target_c;
    state->host_temp_c = model->host_temp_c;
    state->host_temp_valid = model->host_temp_valid;
    state->mcu_temp_c = model->mcu_temp_c;
    state->mcu_temp_valid = model->mcu_temp_valid;
    state->light_on = model->light_on;
    state->light_valid = model->snap.light_present;
    state->link_state = model->link_state;
}

/* Maps allowlisted HTTP commands onto the same typed intents the UI uses. */
static ps_err_t remote_cmd(ps_remote_cmd cmd, void *user_data) {
    ps_app *app = user_data;
    ps_command_intent intent;
    if (app == NULL || !app->session_ready) {
        return PS_ERR_INVALID;
    }
    switch (cmd) {
    case PS_REMOTE_CMD_PAUSE:
        intent = ps_intent_print(PS_INTENT_PRINT_PAUSE);
        break;
    case PS_REMOTE_CMD_RESUME:
        intent = ps_intent_print(PS_INTENT_PRINT_RESUME);
        break;
    case PS_REMOTE_CMD_CANCEL:
        intent = ps_intent_print(PS_INTENT_PRINT_CANCEL);
        break;
    case PS_REMOTE_CMD_LIGHT_ON:
        intent = ps_intent_light_on(0);
        break;
    case PS_REMOTE_CMD_LIGHT_OFF:
        intent = ps_intent_light_off(0);
        break;
    case PS_REMOTE_CMD_ESTOP:
        intent = ps_intent_estop(PS_ESTOP_SAFE);
        break;
    default:
        return PS_ERR_INVALID;
    }
    intent.snapshot_gen = ps_session_generation_get(&app->session);
    intent.confirmed = true;
    return ps_session_submit_intent(&app->session, &intent, ps_now_ms());
}

static void remote_step(ps_app *app, int64_t now) {
    ps_remote_ui_state state;
    if (ps_remote_ui_fd(&app->remote_ui) < 0) {
        return;
    }
    remote_state_fill(app, &state);
    ps_remote_ui_step(&app->remote_ui, &state, remote_cmd, app, now);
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
        if (app->model.active_screen == PS_SCREEN_ID_system) {
            ps_ui_set_model(&app->model);
            ps_ui_refresh_screen();
            return;
        }
    }
#endif
    if (ps_app_files_step(&app->files, &app->model, live, now)) {
        ps_ui_set_model(&app->model);
        ps_ui_refresh_screen();
    } else if (tier_changed) {
        ps_ui_set_model(&app->model);
        ps_ui_refresh_screen();
    } else if (ui_changed) {
        ps_ui_set_model(&app->model);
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
        if (ps_remote_ui_fd(&app->remote_ui) >= 0) {
            fds[count].fd = ps_remote_ui_fd(&app->remote_ui);
            fds[count].events = ps_remote_ui_events(&app->remote_ui);
            count++;
        }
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
        remote_step(app, ps_now_ms());
        sync_ui(app);
        ps_power_step(&app->power, &app->backlight, ps_now_ms());
        ps_app_display_power(app);
    }
    return PS_OK;
}
