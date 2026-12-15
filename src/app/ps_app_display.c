/*
 * Purpose: Binds LVGL's partial RGB565 renderer to the platform framebuffer.
 * Ownership: Allocates only the draw buffer inside the caller's ps_app.
 * Threading: Single-threaded; flush runs inside lv_timer_handler().
 * Lifetime: Buffer is freed by ps_app_display_free; LVGL owns windows/widgets.
 * Related: app/ps_app_internal.h, platform/ps_fbdev.h.
 */
#include "app/ps_app_internal.h"

#include <stdlib.h>

#include "core/ps_time.h"
#include "ui/ps_overlays.h"
#include "ui/ps_ui.h"
#include "ui/screens/ps_calibration.h"

static uint32_t tick_cb(void) {
    return (uint32_t)ps_now_ms();
}

static void flush_cb(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    ps_app *app = lv_display_get_user_data(display);
    if (app != NULL && app->fb.mem != NULL) {
        ps_fbdev_present(&app->fb, area->x1, area->y1, area->x2, area->y2, (const uint16_t *)pixels,
                         lv_area_get_width(area));
        app->flushes++;
    }
    lv_display_flush_ready(display);
}

static void indev_read(lv_indev_t *indev, lv_indev_data_t *data) {
    ps_app *app = lv_indev_get_user_data(indev);
    bool popped = false;
    if (app == NULL) {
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
        ps_calibration_feed(app->touch_last.raw_x, app->touch_last.raw_y, app->touch_last.pressed);
    }
    data->point.x = app->touch_last.x;
    data->point.y = app->touch_last.y;
    data->state = app->touch_last.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

ps_err_t ps_app_display_init(ps_app *app) {
    uint32_t bytes;
    if (app == NULL || app->fb.width <= 0 || app->fb.height <= 0) {
        return PS_ERR_INVALID;
    }
    bytes = (uint32_t)(((size_t)app->fb.width * (size_t)app->fb.height / 4u) * sizeof(uint16_t));
    bytes &= ~3u;
    if (bytes < 1024u) {
        bytes = 1024u;
    }
    app->draw_buf = malloc(bytes);
    if (app->draw_buf == NULL) {
        return PS_ERR_NOMEM;
    }
    lv_tick_set_cb(tick_cb);
    app->display = lv_display_create(app->fb.width, app->fb.height);
    if (app->display == NULL) {
        free(app->draw_buf);
        app->draw_buf = NULL;
        return PS_ERR_NOMEM;
    }
    lv_display_set_user_data(app->display, app);
    lv_display_set_color_format(app->display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(app->display, app->draw_buf, NULL, bytes,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(app->display, flush_cb);
    return PS_OK;
}

void ps_app_indev_init(ps_app *app) {
    if (app == NULL || app->display == NULL) {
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
    lv_indev_set_scroll_throw(app->indev, 8);
    /* Event mode pauses LVGL's 33 ms read timer while idle; the poll loop
     * drives lv_indev_read() directly when evdev has samples. */
    lv_indev_set_mode(app->indev, LV_INDEV_MODE_EVENT);
}

static int32_t clamp_percent(int32_t percent) {
    if (percent < 0) {
        return 0;
    }
    if (percent > 100) {
        return 100;
    }
    return percent;
}

static void apply_display_brightness(ps_app *app, int32_t percent) {
    percent = clamp_percent(percent);
    if (app->backlight.fd > 2) {
        if (app->backlight.applied == percent) {
            app->display_brightness = percent;
            app->display_brightness_valid = true;
            return;
        }
    } else if (app->display_brightness_valid && app->display_brightness == percent) {
        return;
    }
    app->display_brightness = percent;
    app->display_brightness_valid = true;
    (void)ps_backlight_apply(&app->backlight, percent);
}

void ps_app_display_power(ps_app *app) {
    bool fault;
    bool sleeping;
    ps_ambient_overlay_t ambient = PS_AMBIENT_OVERLAY_NONE;
    bool blank = false;
    int32_t brightness;
    if (app == NULL) {
        return;
    }
    fault = ps_overlays_fault_active();
    sleeping = app->power.state == PS_POWER_OFF;
    if (fault) {
        ambient = PS_AMBIENT_OVERLAY_NONE;
        blank = false;
        brightness = 100;
    } else if (sleeping && app->model.ambient_mode == 2) {
        ambient = PS_AMBIENT_OVERLAY_AOD;
        blank = false;
        brightness = app->model.ambient_brightness;
        if (brightness < 10) {
            brightness = 10;
        }
        if (brightness > 100) {
            brightness = 100;
        }
    } else {
        ambient = PS_AMBIENT_OVERLAY_NONE;
        blank = sleeping;
        if (sleeping) {
            brightness = 0;
        } else if (app->power.state == PS_POWER_DIM) {
            brightness = app->power.dim_percent;
        } else {
            brightness = app->backlight.percent;
        }
    }
    ps_overlays_set_ambient(ambient);
    if (app->fb.blanked != blank) {
        if (blank)
            ps_fbdev_clear(&app->fb);
        (void)ps_fbdev_set_blank(&app->fb, blank);
        if (!blank && lv_screen_active())
            lv_obj_invalidate(lv_screen_active());
    }
    apply_display_brightness(app, brightness);
}

bool ps_app_display_dark(ps_app *app) {
    bool sleeping;
    bool fault;
    bool timers_disabled;
    if (app == NULL) {
        return false;
    }
    sleeping = app->power.state == PS_POWER_OFF;
    if (sleeping != app->display_dark) {
        app->display_dark = sleeping;
        ps_ui_set_display_dark(sleeping);
    }
    fault = ps_overlays_fault_active();
    timers_disabled = sleeping && app->model.ambient_mode != 2 && !fault;
    return timers_disabled;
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

bool ps_app_display_active(const ps_app *app, int64_t now) {
    return ps_app_display_active_state(app->touch_down, app->touch_count, app->last_touch_ms,
                                       lv_anim_count_running() > 0, now);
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
    fold_deadline(&deadline, ps_http_async_deadline(&app->console_job));
    fold_deadline(&deadline, ps_http_async_deadline(&app->kinematics_job));
#if PS_TIER_ID >= 3
    fold_deadline(&deadline, ps_app_spools_deadline(&app->spools));
#endif
#if PS_TIER_ID >= 4
    fold_deadline(&deadline, ps_app_updates_deadline(&app->updates));
#endif
    if (dark) {
        timeout = -1;
    } else {
        bool touch_active = app->touch_down || app->touch_count > 0 ||
                            (now - app->last_touch_ms < PS_APP_TOUCH_ACTIVE_MS);
        int cap = touch_active                      ? PS_APP_TOUCH_TICK_MS
                  : ps_app_display_active(app, now) ? PS_APP_ACTIVE_TICK_MS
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
    if (app->touch_count == PS_APP_TOUCH_QUEUE) {
        app->touch_head = (uint8_t)((app->touch_head + 1) % PS_APP_TOUCH_QUEUE);
        app->touch_count--;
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
    app->last_touch_ms = ps_now_ms();
    for (loops = 0; loops < PS_APP_TOUCH_DRAIN_MAX; loops++) {
        ps_touch_event event;
        int64_t now;
        int got = ps_evdev_read(&app->touch, &event);
        if (got < 0) {
            ps_app_touch_disable(app);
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

void ps_app_display_free(ps_app *app) {
    if (app == NULL) {
        return;
    }
    free(app->draw_buf);
    app->draw_buf = NULL;
    app->display = NULL;
    app->indev = NULL;
}
