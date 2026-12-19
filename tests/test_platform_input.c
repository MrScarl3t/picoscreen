/*
 * Purpose: Verifies touch transforms, fbdev conversion, backlight, and bench boot.
 * Ownership: Creates temporary memory framebuffers only; no device access.
 * Threading: Single-threaded; the bench run owns LVGL for its duration.
 * Lifetime: All buffers are closed before main returns.
 * Related: platform headers, app/ps_app.h, tests/ps_test_util.h.
 */
#include <fcntl.h>
#include <linux/input.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app/ps_app.h"
#include "app/ps_app_internal.h"
#include "app/ps_app_sync.h"
#include "app/ps_app_usb.h"
#include "config/ps_settings.h"
#include "core/ps_thumb_cache.h"
#include "core/ps_time.h"
#include "layout/ps_layout.h"
#include "net/ps_http_async.h"
#include "net/ps_url.h"
#include "platform/ps_backlight.h"
#include "platform/ps_evdev.h"
#include "platform/ps_fbdev.h"
#include "platform/ps_usb_mount.h"
#include "ps_test_util.h"
#include "ui/ps_overlays.h"

#include "test_platform_internal.h"

void set_input_event(struct input_event *event, uint16_t type, uint16_t code, int32_t value) {
    memset(event, 0, sizeof(*event));
    event->type = type;
    event->code = code;
    event->value = value;
}

void test_evdev_multi_sample(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    struct input_event batch[12];
    size_t count = 0;
    memset(&dev, 0, sizeof(dev));
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    dev.fd = fds[0];
    dev.width = 800;
    dev.height = 480;
    dev.cal.min_x = 0;
    dev.cal.max_x = 4095;
    dev.cal.min_y = 0;
    dev.cal.max_y = 4095;

    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 4095);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 4095);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 4095);
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));

    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.x == 0 && event.y == 0);
    PS_CHECK(event.raw_x == 0 && event.raw_y == 0);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.x == 799 && event.y == 0);
    PS_CHECK(event.raw_x == 4095 && event.raw_y == 0);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(!event.pressed && event.x == 799 && event.y == 479);
    PS_CHECK(event.raw_x == 4095 && event.raw_y == 4095);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);
    close(fds[0]);
    close(fds[1]);
    dev.fd = -1;
}

void test_evdev_fast_tap_fifo(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    struct input_event batch[8];
    size_t count = 0;
    int32_t want_x;
    int32_t want_y;
    memset(&dev, 0, sizeof(dev));
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    dev.fd = fds[0];
    dev.width = 800;
    dev.height = 480;
    dev.cal.min_x = 0;
    dev.cal.max_x = 4095;
    dev.cal.min_y = 0;
    dev.cal.max_y = 4095;

    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 1000);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 1200);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));

    ps_touch_transform(1000, 1200, &dev.cal, 0, 800, 480, &want_x, &want_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.x == want_x && event.y == want_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(!event.pressed && event.x == want_x && event.y == want_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);
    ps_evdev_close(&dev);
    close(fds[1]);
}

void test_evdev_press_move_release_deadzone(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    struct input_event batch[32];
    size_t count = 0;
    int32_t tap_x;
    int32_t tap_y;
    int32_t move_x;
    int32_t move_y;
    memset(&dev, 0, sizeof(dev));
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    dev.fd = fds[0];
    dev.width = 800;
    dev.height = 480;
    dev.cal.min_x = 0;
    dev.cal.max_x = 4095;
    dev.cal.min_y = 0;
    dev.cal.max_y = 4095;

    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 1000);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 1000);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    /* Sitronix micro-wobble under 4 px must not emit a move. */
    set_input_event(&batch[count++], EV_ABS, ABS_X, 1010);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 1005);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 1300);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 1200);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));

    ps_touch_transform(1000, 1000, &dev.cal, 0, 800, 480, &tap_x, &tap_y);
    ps_touch_transform(1300, 1200, &dev.cal, 0, 800, 480, &move_x, &move_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.x == tap_x && event.y == tap_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.x == move_x && event.y == move_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(!event.pressed && event.x == move_x && event.y == move_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);
    ps_evdev_close(&dev);
    close(fds[1]);
}

void test_evdev_queue_overflow_preserves_release(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    struct input_event batch[128];
    size_t count = 0;
    int read_count = 0;
    bool saw_press = false;
    memset(&dev, 0, sizeof(dev));
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    dev.fd = fds[0];
    dev.width = 800;
    dev.height = 480;
    dev.cal.min_x = 0;
    dev.cal.max_x = 4095;
    dev.cal.min_y = 0;
    dev.cal.max_y = 4095;

    for (int i = 0; i < 20; i++) {
        int32_t raw = 100 + i * 100;
        set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
        set_input_event(&batch[count++], EV_ABS, ABS_X, raw);
        set_input_event(&batch[count++], EV_ABS, ABS_Y, 500);
        set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
        set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 0);
        set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    }
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));
    while (ps_evdev_read(&dev, &event) == 1) {
        read_count++;
        if (event.pressed)
            saw_press = true;
        PS_CHECK(dev.queue_count <= PS_EVDEV_QUEUE_MAX);
    }
    PS_CHECK(read_count > PS_EVDEV_QUEUE_MAX);
    PS_CHECK(saw_press);
    PS_CHECK(!event.pressed && event.raw_x == 2000);
    ps_evdev_close(&dev);
    close(fds[1]);
}

void test_indev_continue_reading(void) {
    static uint8_t draw[320 * 10 * 2];
    ps_app app;
    lv_display_t *display;
    lv_indev_read_cb_t cb;
    lv_indev_data_t data;
    init_test_app(&app);
    lv_init();
    display = lv_display_create(320, 240);
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    app.display = display;
    ps_app_indev_init(&app);
    PS_CHECK(app.indev != NULL);
    cb = lv_indev_get_read_cb(app.indev);
    PS_CHECK(cb != NULL);
    app.touch_queue[0].pressed = true;
    app.touch_queue[0].x = 100;
    app.touch_queue[0].y = 50;
    app.touch_queue[1].pressed = false;
    app.touch_queue[1].x = 100;
    app.touch_queue[1].y = 50;
    app.touch_head = 0;
    app.touch_tail = 2;
    app.touch_count = 2;
    memset(&data, 0, sizeof(data));
    cb(app.indev, &data);
    PS_CHECK(data.state == LV_INDEV_STATE_PRESSED);
    PS_CHECK(data.point.x == 100 && data.point.y == 50);
    PS_CHECK(data.continue_reading);
    PS_CHECK(app.touch_count == 1);
    memset(&data, 0, sizeof(data));
    cb(app.indev, &data);
    PS_CHECK(data.state == LV_INDEV_STATE_RELEASED);
    PS_CHECK(!data.continue_reading);
    PS_CHECK(app.touch_count == 0);
    lv_deinit();
    app.display = NULL;
    app.indev = NULL;
}
