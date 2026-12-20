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

void test_evdev_calibration_sample(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    const ps_touch_cal cal = {100, 900, 100, 900};
    struct input_event batch[8];
    size_t count = 0;
    memset(&dev, 0, sizeof(dev));
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    dev.fd = fds[0];
    dev.width = 320;
    dev.height = 240;
    PS_CHECK(ps_evdev_set_calibration(&dev, &cal) == PS_OK);
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 500);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 500);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 900);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 900);
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.raw_x == 500 && event.raw_y == 500);
    PS_CHECK(event.x == 159 && event.y == 119);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(!event.pressed && event.raw_x == 900 && event.raw_y == 900);
    PS_CHECK(event.x == 319 && event.y == 239);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);
    ps_evdev_close(&dev);
    close(fds[1]);
}

void test_evdev_mt_positions_preferred(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    struct input_event batch[16];
    size_t count = 0;
    int32_t want_x;
    int32_t want_y;
    memset(&dev, 0, sizeof(dev));
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    dev.fd = fds[0];
    dev.has_mt = true;
    dev.width = 800;
    dev.height = 480;
    dev.cal.min_x = 0;
    dev.cal.max_x = 4095;
    dev.cal.min_y = 0;
    dev.cal.max_y = 4095;
    dev.hw_cal = dev.cal;
    dev.hw_cal_valid = true;

    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 100);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 100);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_POSITION_X, 3000);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_POSITION_Y, 2000);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 50);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 50);
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));

    ps_touch_transform(3000, 2000, &dev.cal, 0, 800, 480, &want_x, &want_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.raw_x == 3000 && event.raw_y == 2000);
    PS_CHECK(event.x == want_x && event.y == want_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(!event.pressed && event.raw_x == 3000 && event.raw_y == 2000);
    PS_CHECK(event.x == want_x && event.y == want_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);
    ps_evdev_close(&dev);
    close(fds[1]);
}

void test_evdev_btn_touch_release_clears_slots(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    struct input_event batch[32];
    size_t count = 0;
    int32_t first_x;
    int32_t first_y;
    int32_t second_x;
    int32_t second_y;
    memset(&dev, 0, sizeof(dev));
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    dev.fd = fds[0];
    dev.has_mt = true;
    dev.width = 800;
    dev.height = 480;
    dev.cal.min_x = 0;
    dev.cal.max_x = 4095;
    dev.cal.min_y = 0;
    dev.cal.max_y = 4095;
    dev.hw_cal = dev.cal;
    dev.hw_cal_valid = true;

    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_SLOT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_TRACKING_ID, 7);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_POSITION_X, 1000);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_POSITION_Y, 1000);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));

    ps_touch_transform(1000, 1000, &dev.cal, 0, 800, 480, &first_x, &first_y);
    ps_touch_transform(2000, 1500, &dev.cal, 0, 800, 480, &second_x, &second_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.x == first_x && event.y == first_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(!event.pressed && !dev.pressed && !dev.btn_down && !dev.slot_down[0]);
    PS_CHECK(event.x == first_x && event.y == first_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);

    count = 0;
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_SLOT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_TRACKING_ID, 8);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_POSITION_X, 2000);
    set_input_event(&batch[count++], EV_ABS, ABS_MT_POSITION_Y, 1500);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.x == second_x && event.y == second_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);
    ps_evdev_close(&dev);
    close(fds[1]);
}

void test_evdev_syn_dropped(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    struct input_event batch[16];
    size_t count = 0;
    int32_t want_x = -1;
    int32_t want_y = -1;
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
    set_input_event(&batch[count++], EV_ABS, ABS_X, 2000);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 2000);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_DROPPED, 0);
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 500);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 600);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 700);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(!event.pressed);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);
    PS_CHECK(!dev.pressed);
    PS_CHECK(!dev.btn_down);
    PS_CHECK(dev.have_x && !dev.have_y && dev.raw_x == 700 && dev.raw_y == 0);

    count = 0;
    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 3000);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 4000);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));
    ps_touch_transform(3000, 4000, &dev.cal, 0, 800, 480, &want_x, &want_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 1);
    PS_CHECK(event.pressed && event.raw_x == 3000 && event.raw_y == 4000);
    PS_CHECK(event.x == want_x && event.y == want_y);
    PS_CHECK(ps_evdev_read(&dev, &event) == 0);
    ps_evdev_close(&dev);
    close(fds[1]);
}
