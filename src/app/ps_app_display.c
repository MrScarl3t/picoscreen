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
    if (app == NULL) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    if (app->touch_count > 0) {
        app->touch_last = app->touch_queue[app->touch_head];
        app->touch_head = (uint8_t)((app->touch_head + 1) % PS_APP_TOUCH_QUEUE);
        app->touch_count--;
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
    bytes = (uint32_t)(((size_t)app->fb.width * (size_t)app->fb.height / 10u) * sizeof(uint16_t));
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
}

void ps_app_display_power(ps_app *app) {
    bool off;
    if (app == NULL || app->fb.fd < 0) {
        return;
    }
    off = app->power.state == PS_POWER_OFF;
    if (app->fb.blanked == off) {
        return;
    }
    if (ps_fbdev_set_blank(&app->fb, off) && !off) {
        (void)ps_backlight_apply(&app->backlight, app->backlight.percent);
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
