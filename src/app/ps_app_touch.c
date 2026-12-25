/*
 * Purpose: Feeds evdev touch into LVGL and selects active/idle poll cadence.
 * Ownership: Mutates the caller's ps_app touch queue and LVGL indev only.
 * Threading: Single UI thread; callbacks run inside lv_indev_read().
 * Lifetime: No allocation; touch samples live in ps_app.
 * Related: app/ps_app_display.c, platform/ps_evdev.h, app/ps_app_internal.h.
 */
#include "app/ps_app_internal.h"

#include "core/ps_time.h"
#include "ui/screens/ps_calibration.h"

static void indev_read(lv_indev_t *indev, lv_indev_data_t *data) {
    ps_app *app = lv_indev_get_user_data(indev);
    bool popped = false;
    data->continue_reading = false;
    if (app == NULL) {
        data->point.x = 0;
        data->point.y = 0;
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    if (app->touch_count > 0) {
        app->touch_last = app->touch_queue[app->touch_head];
        app->touch_head = (uint8_t)((app->touch_head + 1) % PS_APP_TOUCH_QUEUE);
        app->touch_count--;
        popped = true;
    }
    if (popped && ps_calibration_active()) {
        ps_calibration_feed_point(app->touch_last.raw_x, app->touch_last.raw_y, app->touch_last.x,
                                  app->touch_last.y, app->touch_last.pressed, true);
    }
    data->point.x = app->touch_last.x;
    data->point.y = app->touch_last.y;
    data->state = app->touch_last.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->continue_reading = app->touch_count > 0;
}

void ps_app_indev_init(ps_app *app) {
    if (app == NULL || app->display == NULL || app->indev != NULL) {
        return;
    }
    app->indev = lv_indev_create();
    if (app->indev == NULL) {
        return;
    }
    lv_indev_set_type(app->indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(app->indev, indev_read);
    lv_indev_set_display(app->indev, app->display);
    lv_indev_set_user_data(app->indev, app);
    lv_indev_set_scroll_limit(app->indev, 24);
    lv_indev_set_scroll_throw(app->indev, 16);
    lv_indev_set_long_press_time(app->indev, 450);
    /* Event mode pauses LVGL's 33 ms read timer while idle; the poll loop
     * drives lv_indev_read() directly when evdev has samples. */
    lv_indev_set_mode(app->indev, LV_INDEV_MODE_EVENT);
}

bool ps_app_display_active_state(bool touch_down, uint32_t touch_count, int64_t last_touch_ms,
                                 bool animation_running, int64_t now) {
    if (touch_down || touch_count > 0) {
        return true;
    }
    if (now - last_touch_ms < PS_APP_TOUCH_ACTIVE_MS) {
        return true;
    }
    return animation_running;
}

static bool tree_scrolling(const lv_obj_t *obj) {
    uint32_t index;
    uint32_t count;
    if (obj == NULL) {
        return false;
    }
    if (lv_obj_is_scrolling(obj)) {
        return true;
    }
    count = lv_obj_get_child_count(obj);
    for (index = 0; index < count; index++) {
        if (tree_scrolling(lv_obj_get_child(obj, (int32_t)index))) {
            return true;
        }
    }
    return false;
}

static bool display_scrolling(const ps_app *app) {
    lv_obj_t *screen;
    if (app->indev != NULL && lv_indev_get_scroll_obj(app->indev) != NULL) {
        return true;
    }
    if (lv_anim_count_running() == 0) {
        return false;
    }
    screen = lv_screen_active();
    return screen != NULL && tree_scrolling(screen);
}

bool ps_app_loop_timers_enabled(bool dark) {
    return !dark;
}

static void fold_deadline(int64_t *deadline, int64_t value) {
    if (value > 0 && (*deadline <= 0 || value < *deadline)) {
        *deadline = value;
    }
}

int ps_app_poll_timeout(const ps_app *app, bool dark, uint32_t idle_ms, int64_t now) {
    int64_t deadline = ps_app_files_deadline(&app->files);
    int timeout;
    fold_deadline(&deadline, app->deadline_ms);
    fold_deadline(&deadline, app->config_save_due_ms);
    fold_deadline(&deadline, app->next_usb_poll_ms);
    fold_deadline(&deadline, app->next_diag_ms);
    if (!app->bench && !app->touch_ready) {
        fold_deadline(&deadline, app->touch_retry_ms);
    }
    if (app->session_ready && app->session.started) {
        const ps_session *session = &app->session;
        if (session->state == PS_SESSION_DISCONNECTED || session->state == PS_SESSION_BACKOFF) {
            fold_deadline(&deadline, session->next_action_ms);
        } else if (session->state == PS_SESSION_CONNECTING) {
            fold_deadline(&deadline, session->ws.handshake_deadline_ms);
            fold_deadline(&deadline, session->ws.stage_deadline_ms);
        } else {
            fold_deadline(&deadline, session->discovery_deadline_ms);
            if (session->cmd_state == PS_CMD_INFLIGHT)
                fold_deadline(&deadline, session->cmd_deadline_ms);
            if (ps_ws_tx_pending(&session->ws)) {
                if (session->tx_deadline_ms == 0)
                    return 0;
                fold_deadline(&deadline, session->tx_deadline_ms);
            }
            if (session->awaiting_pong) {
                fold_deadline(&deadline, session->pong_deadline_ms);
            } else if (session->state == PS_SESSION_LIVE && !ps_ws_tx_pending(&session->ws)) {
                fold_deadline(&deadline, session->last_ping_ms + session->ping_interval_ms);
            }
        }
    }
    fold_deadline(&deadline, ps_http_async_deadline(&app->seed_job));
#if PS_TIER_ID >= 3
    fold_deadline(&deadline, ps_app_spools_deadline(&app->spools));
#endif
#if PS_TIER_ID >= 3
    fold_deadline(&deadline, ps_app_updates_deadline(&app->updates));
    fold_deadline(&deadline, ps_app_update_flow_deadline(app->update_install, now));
#endif
    if (dark) {
        timeout = -1;
    } else {
        bool touch_active = app->touch_down || app->touch_count > 0 ||
                            (now - app->last_touch_ms < PS_APP_TOUCH_ACTIVE_MS) ||
                            display_scrolling(app);
        int cap = touch_active                  ? PS_APP_TOUCH_TICK_MS
                  : lv_anim_count_running() > 0 ? PS_APP_ACTIVE_TICK_MS
                                                : PS_APP_IDLE_TICK_MS;
        timeout = idle_ms < (uint32_t)cap ? (int)idle_ms : cap;
    }
    if (deadline > 0) {
        int64_t remaining = deadline > now ? deadline - now : 0;
        if (timeout < 0 || remaining < (int64_t)timeout) {
            timeout = remaining > INT32_MAX ? INT32_MAX : (int)remaining;
        }
    }
    return timeout;
}

static void touch_enqueue(ps_app *app, const ps_touch_event *event) {
    ps_app_touch_sample *slot;
    if (app->touch_count > 0) {
        uint8_t tail_index =
            (uint8_t)((app->touch_tail + PS_APP_TOUCH_QUEUE - 1u) % PS_APP_TOUCH_QUEUE);
        ps_app_touch_sample *tail = &app->touch_queue[tail_index];
        if (tail->pressed == event->pressed) {
            if (!event->pressed) {
                tail->x = event->x;
                tail->y = event->y;
                tail->raw_x = event->raw_x;
                tail->raw_y = event->raw_y;
                return;
            }
            if (app->touch_count >= 2) {
                uint8_t prev_index =
                    (uint8_t)((tail_index + PS_APP_TOUCH_QUEUE - 1u) % PS_APP_TOUCH_QUEUE);
                if (app->touch_queue[prev_index].pressed) {
                    tail->x = event->x;
                    tail->y = event->y;
                    tail->raw_x = event->raw_x;
                    tail->raw_y = event->raw_y;
                    return;
                }
            }
            if (tail->x == event->x && tail->y == event->y) {
                return;
            }
        }
    }
    if (app->touch_count == PS_APP_TOUCH_QUEUE) {
        bool dropped_pressed = app->touch_queue[app->touch_head].pressed;
        app->touch_head = (uint8_t)((app->touch_head + 1) % PS_APP_TOUCH_QUEUE);
        app->touch_count--;
        if (dropped_pressed) {
            while (app->touch_count > 0 && app->touch_queue[app->touch_head].pressed) {
                app->touch_head = (uint8_t)((app->touch_head + 1) % PS_APP_TOUCH_QUEUE);
                app->touch_count--;
            }
            if (app->touch_count > 0 && !app->touch_queue[app->touch_head].pressed) {
                app->touch_head = (uint8_t)((app->touch_head + 1) % PS_APP_TOUCH_QUEUE);
                app->touch_count--;
            }
        }
    }
    slot = &app->touch_queue[app->touch_tail];
    slot->pressed = event->pressed;
    slot->x = event->x;
    slot->y = event->y;
    slot->raw_x = event->raw_x;
    slot->raw_y = event->raw_y;
    app->touch_tail = (uint8_t)((app->touch_tail + 1) % PS_APP_TOUCH_QUEUE);
    app->touch_count++;
}

/* Drains every queued evdev frame (bounded) instead of stopping at 32. */
void ps_app_touch_poll(ps_app *app) {
    int loops;
    for (loops = 0; loops < PS_APP_TOUCH_DRAIN_MAX; loops++) {
        ps_touch_event event;
        int64_t now;
        int got = ps_evdev_read(&app->touch, &event);
        if (got < 0) {
            ps_app_touch_disable(app);
            if (app->indev != NULL) {
                lv_indev_read(app->indev);
            }
            return;
        }
        if (got == 0) {
            break;
        }
        now = ps_now_ms();
        app->last_touch_ms = now;
        app->touch_down = event.pressed;
        if (!ps_power_touch(&app->power, &app->backlight, event.pressed, now)) {
            app->touch_count = 0;
            app->touch_head = 0;
            app->touch_tail = 0;
            app->touch_last.pressed = false;
            app->touch_down = false;
            if (app->indev != NULL) {
                lv_indev_read(app->indev);
            }
            continue;
        }
        /* Flush one queued point so a burst keeps chronological order. */
        if (app->touch_count == PS_APP_TOUCH_QUEUE && app->indev != NULL) {
            lv_indev_read(app->indev);
        }
        touch_enqueue(app, &event);
    }
    if (app->indev != NULL) {
        uint32_t guard = 0;
        while (app->touch_count > 0 && guard++ < PS_APP_TOUCH_QUEUE) {
            lv_indev_read(app->indev);
        }
    }
}

void ps_app_touch_apply_calibration(ps_app *app, bool clear_invalid) {
    ps_touch_cal cal;
    if (app == NULL || !app->touch_ready) {
        return;
    }
    cal.min_x = ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MIN_X);
    cal.max_x = ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MAX_X);
    cal.min_y = ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MIN_Y);
    cal.max_y = ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MAX_Y);
    if (cal.max_x > cal.min_x && cal.max_y > cal.min_y) {
        (void)ps_evdev_set_calibration(&app->touch, &cal);
    } else if (clear_invalid) {
        (void)ps_evdev_set_calibration(&app->touch, NULL);
    }
}
