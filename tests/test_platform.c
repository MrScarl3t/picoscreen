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

static void init_test_app(ps_app *app);
static void set_input_event(struct input_event *event, uint16_t type, uint16_t code, int32_t value);

static void expect_point(const char *label, int32_t raw_x, int32_t raw_y, const ps_touch_cal *cal,
                         int32_t rotation, int32_t width, int32_t height, int32_t want_x,
                         int32_t want_y) {
    int32_t got_x = -1;
    int32_t got_y = -1;
    ps_touch_transform(raw_x, raw_y, cal, rotation, width, height, &got_x, &got_y);
    if (got_x != want_x || got_y != want_y) {
        printf("touch %s: got (%d,%d) want (%d,%d)\n", label, got_x, got_y, want_x, want_y);
        PS_CHECK(got_x == want_x);
        PS_CHECK(got_y == want_y);
    }
}

static void test_touch_rotations(void) {
    const ps_touch_cal cal = {0, 4095, 0, 4095};
    const ps_touch_cal inset = {100, 900, 100, 900};
    int32_t x = -1;
    int32_t y = -1;

    expect_point("rot0 origin", 0, 0, &cal, 0, 800, 480, 0, 0);
    expect_point("rot0 far", 4095, 4095, &cal, 0, 800, 480, 799, 479);
    expect_point("rot90 origin", 0, 0, &cal, 90, 800, 480, 0, 479);
    expect_point("rot90 x", 4095, 0, &cal, 90, 800, 480, 0, 0);
    expect_point("rot90 y", 0, 4095, &cal, 90, 800, 480, 799, 479);
    expect_point("rot90 far", 4095, 4095, &cal, 90, 800, 480, 799, 0);
    expect_point("rot180 origin", 0, 0, &cal, 180, 800, 480, 799, 479);
    expect_point("rot180 far", 4095, 4095, &cal, 180, 800, 480, 0, 0);
    expect_point("rot270 origin", 0, 0, &cal, 270, 800, 480, 799, 0);
    expect_point("rot270 x", 4095, 0, &cal, 270, 800, 480, 799, 479);
    expect_point("rot270 y", 0, 4095, &cal, 270, 800, 480, 0, 0);
    expect_point("rot270 far", 4095, 4095, &cal, 270, 800, 480, 0, 479);
    expect_point("clamp low", 0, 0, &inset, 0, 320, 240, 0, 0);
    expect_point("clamp high", 4000, 4000, &inset, 0, 320, 240, 319, 239);
    ps_touch_transform(0, 0, &inset, 0, 320, 240, &x, &y);
    PS_CHECK(x >= 0 && y >= 0);
    {
        ps_touch_cal extreme = {INT32_MIN, INT32_MAX, INT32_MIN, INT32_MAX};
        ps_touch_transform(0, 0, &extreme, 0, 800, 480, &x, &y);
        PS_CHECK(x > 300 && x < 500 && y > 160 && y < 320);
    }
}

static void test_fbdev_rgb565(void) {
    ps_fbdev fb;
    uint16_t source[4 * 3];
    uint16_t partial[4 * 2];
    int32_t index;
    PS_CHECK(ps_fbdev_open_memory(&fb, 4, 3) == PS_OK);
    for (index = 0; index < 12; index++) {
        source[index] = (uint16_t)(0x1000u * (uint16_t)index + 0x0123u);
    }
    ps_fbdev_present(&fb, 0, 0, 3, 2, source, 4);
    PS_CHECK(memcmp(fb.mem, source, sizeof(source)) == 0);
    for (index = 0; index < 8; index++) {
        partial[index] = (uint16_t)(0xA000u + (uint16_t)index);
    }
    ps_fbdev_present(&fb, 1, 0, 2, 1, partial, 2);
    PS_CHECK(memcmp(fb.mem + 1 * 2, partial, 2 * sizeof(uint16_t)) == 0);
    PS_CHECK(memcmp(fb.mem + fb.stride + 1 * 2, partial + 2, 2 * sizeof(uint16_t)) == 0);
    ps_fbdev_present(&fb, -2, -2, 0, 0, source, 4);
    PS_CHECK(((const uint16_t *)fb.mem)[0] == source[2 * 4 + 2]);
    ps_fbdev_close(&fb);
    PS_CHECK(fb.mem == NULL);
}

static void test_fbdev_argb32(void) {
    ps_fbdev fb;
    const uint16_t colors[3] = {0xF800u, 0x07E0u, 0x001Fu};
    const uint32_t *words;
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 3, 1, 32, 0) == PS_OK);
    PS_CHECK(fb.bpp == 32);
    ps_fbdev_present(&fb, 0, 0, 2, 0, colors, 3);
    words = (const uint32_t *)fb.mem;
    PS_CHECK(words[0] == 0x00FF0000u);
    PS_CHECK(words[1] == 0x0000FF00u);
    PS_CHECK(words[2] == 0x000000FFu);
    ps_fbdev_close(&fb);
}

static void test_fbdev_argb32_alpha(void) {
    ps_fbdev fb;
    const uint16_t colors[3] = {0xF800u, 0x07E0u, 0x001Fu};
    const uint16_t rotated_color = 0xF800u;
    uint32_t *words;
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 3, 1, 32, 0) == PS_OK);
    fb.a_off = 24;
    fb.a_len = 8;
    PS_CHECK(ps_fbdev_alpha_bits(&fb) == 0xFF000000u);
    ps_fbdev_present(&fb, 0, 0, 2, 0, colors, 3);
    words = (uint32_t *)fb.mem;
    PS_CHECK(words[0] == 0xFFFF0000u);
    PS_CHECK(words[1] == 0xFF00FF00u);
    PS_CHECK(words[2] == 0xFF0000FFu);
    ps_fbdev_clear(&fb);
    PS_CHECK(words[0] == 0xFF000000u);
    PS_CHECK(words[1] == 0xFF000000u);
    PS_CHECK(words[2] == 0xFF000000u);
    ps_fbdev_close(&fb);

    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 2, 3, 32, 90) == PS_OK);
    fb.a_off = 24;
    fb.a_len = 8;
    PS_CHECK(fb.width == 3 && fb.height == 2);
    ps_fbdev_present(&fb, 0, 0, 0, 0, &rotated_color, 1);
    words = (uint32_t *)fb.mem;
    /* rot90 maps logical (0,0) to physical (height-1, 0) = (1, 0). */
    PS_CHECK(words[1] == 0xFFFF0000u);
    ps_fbdev_clear(&fb);
    PS_CHECK(words[0] == 0xFF000000u && words[1] == 0xFF000000u);
    PS_CHECK(words[2] == 0xFF000000u && words[3] == 0xFF000000u);
    PS_CHECK(words[4] == 0xFF000000u && words[5] == 0xFF000000u);
    ps_fbdev_close(&fb);
}

static void test_fbdev_memory_overflow(void) {
    ps_fbdev fb;
    memset(&fb, 0, sizeof(fb));
    fb.fd = -1;
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, INT32_MAX, INT32_MAX, 16, 0) == PS_ERR_TOO_LARGE);
    PS_CHECK(fb.mem == NULL);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, INT32_MAX, INT32_MAX, 32, 0) == PS_ERR_TOO_LARGE);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, INT32_MAX, 1, 32, 0) == PS_ERR_TOO_LARGE);
    PS_CHECK(fb.mem == NULL);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 0, 1, 16, 0) == PS_ERR_INVALID);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 1, -1, 16, 0) == PS_ERR_INVALID);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 4, 3, 8, 0) == PS_ERR_INVALID);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 4, 3, 16, 45) == PS_ERR_INVALID);
}

static void test_fbdev_set_rotation_live(void) {
    ps_fbdev fb;
    PS_CHECK(ps_fbdev_open_memory(&fb, 320, 240) == PS_OK);
    PS_CHECK(fb.width == 320 && fb.height == 240 && fb.rotation == 0);
    PS_CHECK(ps_fbdev_set_rotation(&fb, 90));
    PS_CHECK(fb.rotation == 90 && fb.width == 240 && fb.height == 320);
    PS_CHECK(!ps_fbdev_set_rotation(&fb, 45));
    PS_CHECK(fb.rotation == 90 && fb.width == 240 && fb.height == 320);
    PS_CHECK(ps_fbdev_set_rotation(&fb, 180));
    PS_CHECK(fb.rotation == 180 && fb.width == 320 && fb.height == 240);
    PS_CHECK(ps_fbdev_set_rotation(&fb, 270));
    PS_CHECK(fb.rotation == 270 && fb.width == 240 && fb.height == 320);
    PS_CHECK(ps_fbdev_set_rotation(&fb, 0));
    PS_CHECK(fb.rotation == 0 && fb.width == 320 && fb.height == 240);
    PS_CHECK(!ps_fbdev_set_rotation(NULL, 90));
    ps_fbdev_close(&fb);
}

static void test_evdev_set_rotation_live(void) {
    ps_evdev dev;
    memset(&dev, 0, sizeof(dev));
    dev.fd = -1;
    dev.width = 800;
    dev.height = 480;
    dev.cal.min_x = 0;
    dev.cal.max_x = 4095;
    dev.cal.min_y = 0;
    dev.cal.max_y = 4095;
    dev.raw_x = 0;
    dev.raw_y = 0;
    dev.have_x = true;
    dev.have_y = true;
    PS_CHECK(ps_evdev_set_rotation(&dev, 90));
    PS_CHECK(dev.rotation == 90 && dev.x == 0 && dev.y == 479);
    PS_CHECK(ps_evdev_set_rotation(&dev, 180));
    PS_CHECK(dev.rotation == 180 && dev.x == 799 && dev.y == 479);
    PS_CHECK(!ps_evdev_set_rotation(&dev, 45));
    PS_CHECK(dev.rotation == 180 && dev.x == 799 && dev.y == 479);
    PS_CHECK(ps_evdev_set_rotation(&dev, 270));
    PS_CHECK(dev.rotation == 270 && dev.x == 799 && dev.y == 0);
    PS_CHECK(ps_evdev_set_rotation(&dev, 0));
    PS_CHECK(dev.rotation == 0 && dev.x == 0 && dev.y == 0);
    PS_CHECK(!ps_evdev_set_rotation(NULL, 90));
    dev.have_x = false;
    dev.x = 5;
    dev.y = 7;
    PS_CHECK(ps_evdev_set_rotation(&dev, 90));
    PS_CHECK(dev.rotation == 90 && dev.x == 5 && dev.y == 7);
    ps_evdev_close(&dev);
}

static void test_evdev_calibration_bounds(void) {
    ps_evdev dev;
    ps_touch_cal hw = {0, 4095, 0, 4095};
    ps_touch_cal cal = {100, 900, 100, 900};
    ps_touch_cal invalid = {500, 500, 0, 100};
    ps_touch_cal zero = {0, 0, 0, 0};
    memset(&dev, 0, sizeof(dev));
    dev.fd = -1;
    dev.width = 320;
    dev.height = 240;
    dev.hw_cal = hw;
    dev.hw_cal_valid = true;
    dev.cal = hw;
    dev.raw_x = 500;
    dev.raw_y = 500;
    dev.have_x = true;
    dev.have_y = true;
    PS_CHECK(ps_evdev_set_calibration(&dev, &cal) == PS_OK);
    PS_CHECK(dev.cal.min_x == 100 && dev.cal.max_x == 900);
    PS_CHECK(dev.cal.min_y == 100 && dev.cal.max_y == 900);
    PS_CHECK(dev.x == 159 && dev.y == 119);
    PS_CHECK(ps_evdev_set_calibration(&dev, &invalid) == PS_ERR_INVALID);
    PS_CHECK(dev.cal.min_x == 100 && dev.cal.max_x == 900);
    PS_CHECK(ps_evdev_set_calibration(&dev, NULL) == PS_OK);
    PS_CHECK(dev.cal.min_x == 0 && dev.cal.max_x == 4095);
    PS_CHECK(dev.cal.min_y == 0 && dev.cal.max_y == 4095);
    PS_CHECK(dev.x == 38 && dev.y == 29);
    PS_CHECK(ps_evdev_set_calibration(&dev, &cal) == PS_OK);
    PS_CHECK(dev.x == 159 && dev.y == 119);
    PS_CHECK(ps_evdev_set_calibration(&dev, &zero) == PS_OK);
    PS_CHECK(dev.cal.min_x == 0 && dev.cal.max_x == 4095);
    PS_CHECK(dev.cal.min_y == 0 && dev.cal.max_y == 4095);
    PS_CHECK(dev.x == 38 && dev.y == 29);
    PS_CHECK(ps_evdev_set_calibration(NULL, &cal) == PS_ERR_INVALID);
    ps_evdev_close(&dev);
}

static void test_evdev_calibration_sample(void) {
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

static void test_evdev_mt_positions_preferred(void) {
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

static void test_evdev_btn_touch_release_clears_slots(void) {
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

static void test_evdev_syn_dropped(void) {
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

static void test_evdev_eof_and_open_failure(void) {
    int fds[2];
    ps_evdev dev;
    ps_touch_event event;
    memset(&dev, 0, sizeof(dev));
    dev.fd = -1;
    PS_CHECK(ps_evdev_open(&dev, "/dev/null", 0) == PS_ERR_UNSUPPORTED);
    PS_CHECK(dev.fd == -1);
    PS_CHECK(ps_evdev_open(&dev, "/nonexistent/picoscreen-touch", 0) == PS_ERR_IO);
    PS_CHECK(dev.fd == -1);
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    dev.fd = fds[0];
    dev.width = 800;
    dev.height = 480;
    dev.cal.min_x = 0;
    dev.cal.max_x = 4095;
    dev.cal.min_y = 0;
    dev.cal.max_y = 4095;
    close(fds[1]);
    PS_CHECK(ps_evdev_read(&dev, &event) == -1);
    PS_CHECK(dev.fd == -1);
    PS_CHECK(fcntl(fds[0], F_GETFD) == -1);
    PS_CHECK(ps_evdev_read(&dev, &event) == -1);
}

static void test_app_touch_calibration_apply(void) {
    ps_app app;
    ps_touch_cal hw = {0, 4095, 0, 4095};
    init_test_app(&app);
    ps_settings_defaults(&app.options.settings);
    app.touch_ready = true;
    app.touch.width = 800;
    app.touch.height = 480;
    app.touch.cal = hw;
    app.touch.hw_cal = hw;
    app.touch.hw_cal_valid = true;
    ps_app_touch_apply_calibration(&app, false);
    PS_CHECK(app.touch.cal.max_x == 4095 && app.touch.cal.max_y == 4095);
    PS_CHECK(ps_setting_set_int(&app.options.settings, PS_SET_TOUCH_MIN_X, 100) == PS_OK);
    PS_CHECK(ps_setting_set_int(&app.options.settings, PS_SET_TOUCH_MAX_X, 900) == PS_OK);
    PS_CHECK(ps_setting_set_int(&app.options.settings, PS_SET_TOUCH_MIN_Y, 200) == PS_OK);
    PS_CHECK(ps_setting_set_int(&app.options.settings, PS_SET_TOUCH_MAX_Y, 800) == PS_OK);
    ps_app_touch_apply_calibration(&app, false);
    PS_CHECK(app.touch.cal.min_x == 100 && app.touch.cal.max_x == 900);
    PS_CHECK(app.touch.cal.min_y == 200 && app.touch.cal.max_y == 800);
    PS_CHECK(ps_app_cfg_set(&app, "touch.max_x", "1000"));
    PS_CHECK(app.touch.cal.min_x == 100 && app.touch.cal.max_x == 1000);
    PS_CHECK(ps_app_cfg_set(&app, "touch.min_x", "1200"));
    PS_CHECK(app.touch.cal.min_x == 0 && app.touch.cal.max_x == 4095);
    PS_CHECK(ps_app_cfg_set(&app, "touch.min_x", "100"));
    PS_CHECK(app.touch.cal.min_x == 100 && app.touch.cal.max_x == 1000);
    PS_CHECK(!ps_app_cfg_set(&app, "touch.bogus", "1"));
    PS_CHECK(!ps_app_cfg_set(&app, "touch.max_x", "9999999"));
    PS_CHECK(ps_setting_set_int(&app.options.settings, PS_SET_TOUCH_MIN_Y, 900) == PS_OK);
    ps_app_touch_apply_calibration(&app, true);
    PS_CHECK(app.touch.cal.min_x == 0 && app.touch.cal.max_x == 4095);
    PS_CHECK(app.touch.cal.min_y == 0 && app.touch.cal.max_y == 4095);
}

static void test_fbdev_rotation(void) {
    ps_fbdev fb;
    const uint16_t logical[4 * 2] = {0x0001u, 0x0002u, 0x0003u, 0x0004u,
                                     0x0011u, 0x0012u, 0x0013u, 0x0014u};
    const uint16_t *physical;
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 2, 4, 16, 90) == PS_OK);
    PS_CHECK(fb.width == 4 && fb.height == 2);
    ps_fbdev_present(&fb, 0, 0, 3, 1, logical, 4);
    physical = (const uint16_t *)fb.mem;
    PS_CHECK(physical[0 * 2 + 1] == logical[0]);
    PS_CHECK(physical[3 * 2 + 1] == logical[3]);
    PS_CHECK(physical[0 * 2 + 0] == logical[4]);
    PS_CHECK(physical[3 * 2 + 0] == logical[7]);
    ps_fbdev_close(&fb);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 2, 4, 16, 180) == PS_OK);
    PS_CHECK(fb.width == 2 && fb.height == 4);
    ps_fbdev_present(&fb, 0, 0, 1, 3, logical, 2);
    physical = (const uint16_t *)fb.mem;
    PS_CHECK(physical[3 * 2 + 1] == logical[0]);
    PS_CHECK(physical[0 * 2 + 0] == logical[7]);
    ps_fbdev_close(&fb);
}

static void test_power_set_auto_sleep(void) {
    ps_power power;
    ps_backlight bl;
    int64_t activity;
    memset(&bl, 0, sizeof(bl));
    bl.fd = -1;
    bl.percent = 100;
    ps_power_init(&power, 10, 40);
    activity = power.last_activity_ms;
    ps_power_set_auto_sleep(&power, 600);
    PS_CHECK(power.off_after_ms == 600000);
    PS_CHECK(power.dim_after_ms == 400000);
    PS_CHECK(power.dim_percent == 40);
    PS_CHECK(power.last_activity_ms == activity);
    PS_CHECK(power.state == PS_POWER_AWAKE);
    ps_power_set_auto_sleep(&power, 5);
    PS_CHECK(power.off_after_ms == 5000);
    PS_CHECK(power.dim_after_ms == 3333);
    ps_power_set_auto_sleep(&power, 1);
    PS_CHECK(power.off_after_ms == 1000);
    PS_CHECK(power.dim_after_ms == 1000);
    power.state = PS_POWER_DIM;
    ps_power_set_auto_sleep(&power, 300);
    PS_CHECK(power.off_after_ms == 300000);
    PS_CHECK(power.dim_after_ms == 200000);
    PS_CHECK(power.dim_percent == 40);
    PS_CHECK(power.state == PS_POWER_DIM);
    ps_power_set_auto_sleep(&power, 0);
    PS_CHECK(power.off_after_ms == 0);
    PS_CHECK(power.dim_after_ms == 0);
    PS_CHECK(power.dim_percent == 40);
    PS_CHECK(power.state == PS_POWER_DIM);
    ps_power_set_auto_sleep(NULL, 10);
    ps_power_init(&power, 30, 40);
    ps_power_wake(&power, &bl, 1000);
    ps_power_set_auto_sleep(&power, 6);
    ps_power_step(&power, &bl, 5000);
    PS_CHECK(power.state == PS_POWER_DIM);
    ps_power_step(&power, &bl, 7000);
    PS_CHECK(power.state == PS_POWER_OFF);
}

static void test_backlight_and_power(void) {
    ps_backlight bl;
    ps_power power;
    ps_fbdev fb;
    memset(&bl, 0, sizeof(bl));
    bl.fd = -1;
    bl.percent = 100;
    ps_power_init(&power, 10, 40);
    PS_CHECK(power.dim_percent == 40);
    PS_CHECK(ps_backlight_value(0, 200) == 0);
    PS_CHECK(ps_backlight_value(50, 200) == 100);
    PS_CHECK(ps_backlight_value(100, 200) == 200);
    PS_CHECK(ps_backlight_value(100, 1) == 1);
    PS_CHECK(ps_backlight_value(250, 100) == 100);
    PS_CHECK(ps_backlight_value(25, 0) == 0);
    ps_power_init(&power, 10, 20);
    ps_power_wake(&power, &bl, 1000);
    ps_power_step(&power, &bl, 8000);
    PS_CHECK(power.state == PS_POWER_DIM);
    ps_power_step(&power, &bl, 12000);
    PS_CHECK(power.state == PS_POWER_OFF);
    PS_CHECK(!ps_power_touch(&power, &bl, true, 13000));
    PS_CHECK(power.state == PS_POWER_AWAKE);
    PS_CHECK(!ps_power_touch(&power, &bl, true, 13100));
    PS_CHECK(!ps_power_touch(&power, &bl, false, 13200));
    PS_CHECK(ps_power_touch(&power, &bl, true, 13300));
    PS_CHECK(ps_power_touch(&power, &bl, false, 13400));
    ps_power_init(&power, 0, 20);
    ps_power_step(&power, &bl, 999999);
    PS_CHECK(power.state == PS_POWER_AWAKE);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 4, 2, 16, 0) == PS_OK);
    PS_CHECK(!fb.blanked);
    PS_CHECK(!ps_fbdev_set_blank(&fb, true));
    PS_CHECK(!fb.blanked);
    ps_fbdev_close(&fb);
}

typedef struct ps_test_server {
    int listener;
} ps_test_server;

static void *serve_once(void *arg) {
    static const char reply[] =
        "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
    ps_test_server *server = arg;
    char request[512];
    int client = accept(server->listener, NULL, NULL);
    if (client < 0) {
        return NULL;
    }
    {
        ssize_t got = read(client, request, sizeof(request));
        ssize_t sent = write(client, reply, sizeof(reply) - 1);
        (void)got;
        (void)sent;
    }
    close(client);
    return NULL;
}

static void test_http_async(void) {
    ps_test_server server;
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    ps_http_async job;
    ps_http_response response;
    ps_url parsed;
    pthread_t thread;
    char url[64];
    int64_t deadline;
    memset(&address, 0, sizeof(address));
    server.listener = socket(AF_INET, SOCK_STREAM, 0);
    PS_CHECK(server.listener >= 0);
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    PS_CHECK(bind(server.listener, (struct sockaddr *)&address, sizeof(address)) == 0);
    PS_CHECK(listen(server.listener, 1) == 0);
    PS_CHECK(getsockname(server.listener, (struct sockaddr *)&address, &address_length) == 0);
    snprintf(url, sizeof(url), "http://127.0.0.1:%u", (unsigned)ntohs(address.sin_port));
    PS_CHECK(ps_url_parse(url, &parsed) == PS_OK);
    PS_CHECK(pthread_create(&thread, NULL, serve_once, &server) == 0);
    memset(&job, 0, sizeof(job));
    job.fd = -1;
    memset(&response, 0, sizeof(response));
    PS_CHECK(ps_http_async_begin(&job, &parsed, "/x", NULL, NULL) == PS_OK);
    deadline = ps_now_ms() + 2000;
    while (ps_http_async_active(&job) && ps_now_ms() < deadline) {
        struct pollfd probe = {job.fd, ps_http_async_events(&job), 0};
        (void)poll(&probe, 1, 10);
        (void)ps_http_async_step(&job, &response);
    }
    PS_CHECK(!ps_http_async_active(&job));
    PS_CHECK(ps_http_async_error(&job) == PS_OK);
    PS_CHECK(response.status == 200);
    PS_CHECK(response.body_length == 2);
    PS_CHECK(strcmp(response.body, "ok") == 0);
    close(server.listener);
    pthread_join(thread, NULL);
    ps_http_async_abort(&job);
}

static void init_test_app(ps_app *app) {
    memset(app, 0, sizeof(*app));
    app->fb.fd = -1;
    app->touch.fd = -1;
    app->backlight.fd = -1;
    app->files.job.fd = -1;
    app->usb.job.fd = -1;
    ps_usb_mount_init(&app->usb_mount);
    app->console_job.fd = -1;
    app->kinematics_job.fd = -1;
    app->calibration_job.fd = -1;
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
}

static void test_adaptive_tick_and_dark(void) {
    ps_app app;
    ps_backlight bl;
    bool dark;
    init_test_app(&app);
    memset(&bl, 0, sizeof(bl));
    bl.fd = -1;
    bl.percent = 100;
    ps_power_init(&app.power, 10, 40);
    ps_power_wake(&app.power, &bl, 1000);
    app.last_touch_ms = 1000;
    PS_CHECK(ps_app_display_active_state(false, 0, 1000, false, 2499));
    PS_CHECK(!ps_app_display_active_state(false, 0, 1000, false, 2500));
    PS_CHECK(ps_app_display_active_state(false, 0, 0, true, 5000));
    PS_CHECK(ps_app_display_active_state(true, 0, 0, false, 5000));
    PS_CHECK(ps_app_display_active_state(false, 1, 0, false, 5000));
    PS_CHECK(ps_app_poll_timeout(&app, false, UINT32_MAX, 2499) == PS_APP_TOUCH_TICK_MS);
    PS_CHECK(ps_app_poll_timeout(&app, false, UINT32_MAX, 2500) == PS_APP_IDLE_TICK_MS);
    PS_CHECK(ps_app_poll_timeout(&app, false, 17, 2500) == 17);
    PS_CHECK(ps_app_poll_timeout(&app, false, 900, 2500) == PS_APP_IDLE_TICK_MS);
    app.last_touch_ms = 0;
    app.touch_down = true;
    PS_CHECK(ps_app_poll_timeout(&app, false, UINT32_MAX, 100000) == PS_APP_TOUCH_TICK_MS);
    app.touch_down = false;
    app.touch_count = 1;
    PS_CHECK(ps_app_poll_timeout(&app, false, UINT32_MAX, 100000) == PS_APP_TOUCH_TICK_MS);
    app.touch_count = 0;
    PS_CHECK(ps_app_poll_timeout(&app, false, UINT32_MAX, 100000) == PS_APP_IDLE_TICK_MS);
    ps_power_step(&app.power, &bl, 20000);
    PS_CHECK(app.power.state == PS_POWER_OFF);
    dark = ps_app_display_dark(&app);
    PS_CHECK(dark);
    PS_CHECK(!ps_app_loop_timers_enabled(dark));
    PS_CHECK(ps_app_poll_timeout(&app, dark, 0, 20000) == -1);
    app.last_touch_ms = 20001;
    PS_CHECK(!ps_power_touch(&app.power, &bl, true, 20001));
    PS_CHECK(app.power.state == PS_POWER_AWAKE);
    dark = ps_app_display_dark(&app);
    PS_CHECK(!dark);
    PS_CHECK(ps_app_loop_timers_enabled(dark));
    PS_CHECK(ps_app_poll_timeout(&app, dark, UINT32_MAX, 20001) == PS_APP_TOUCH_TICK_MS);
}

static void test_display_ambient_modes(void) {
    ps_app app;
    init_test_app(&app);
    app.backlight.percent = 100;
    app.model.ambient_brightness = 25;
    ps_power_init(&app.power, 10, 40);
    ps_power_wake(&app.power, &app.backlight, 1000);
    ps_power_step(&app.power, &app.backlight, 20000);
    PS_CHECK(app.power.state == PS_POWER_OFF);

    app.model.ambient_mode = 1; /* black screen */
    PS_CHECK(ps_app_display_dark(&app));
    ps_app_display_power(&app);
    PS_CHECK(!ps_overlays_ambient_aod());
    PS_CHECK(app.display_brightness_valid && app.display_brightness == 0);

    app.model.ambient_mode = 2; /* always-on info */
    PS_CHECK(!ps_app_display_dark(&app));
    ps_app_display_power(&app);
    PS_CHECK(ps_overlays_ambient_aod());
    PS_CHECK(app.display_brightness == 25);

    app.model.ambient_brightness = 1;
    ps_app_display_power(&app);
    PS_CHECK(app.display_brightness == 10);
    app.model.ambient_brightness = 250;
    ps_app_display_power(&app);
    PS_CHECK(app.display_brightness == 100);
    app.model.ambient_brightness = 25;
    ps_app_display_power(&app);
    PS_CHECK(app.display_brightness == 25);

    PS_CHECK(!ps_power_touch(&app.power, &app.backlight, true, 20001));
    PS_CHECK(app.power.state == PS_POWER_AWAKE);
    PS_CHECK(!ps_app_display_dark(&app));
    ps_app_display_power(&app);
    PS_CHECK(!ps_overlays_ambient_aod());
    PS_CHECK(app.display_brightness == 100);

    ps_power_wake(&app.power, &app.backlight, 21000);
    ps_power_step(&app.power, &app.backlight, 40000);
    PS_CHECK(app.power.state == PS_POWER_OFF);
    app.model.ambient_mode = 1;
    PS_CHECK(ps_app_display_dark(&app));
    ps_app_display_power(&app);
    PS_CHECK(!ps_overlays_ambient_aod());
    PS_CHECK(app.display_brightness == 0);
}

static void set_input_event(struct input_event *event, uint16_t type, uint16_t code,
                            int32_t value) {
    memset(event, 0, sizeof(*event));
    event->type = type;
    event->code = code;
    event->value = value;
}

static void test_evdev_multi_sample(void) {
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

static void test_evdev_fast_tap_fifo(void) {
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

static void test_evdev_press_move_release_deadzone(void) {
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

static void test_evdev_queue_overflow_preserves_release(void) {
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

static void test_indev_continue_reading(void) {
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

static void test_touch_poll_drains_all(void) {
    int fds[2];
    ps_app app;
    struct input_event batch[8];
    size_t count = 0;
    init_test_app(&app);
    memset(&app.backlight, 0, sizeof(app.backlight));
    app.backlight.fd = -1;
    app.backlight.percent = 100;
    ps_power_init(&app.power, 0, 40);
    PS_CHECK(pipe(fds) == 0);
    PS_CHECK(fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0);
    memset(&app.touch, 0, sizeof(app.touch));
    app.touch.fd = fds[0];
    app.touch.width = 800;
    app.touch.height = 480;
    app.touch.cal.min_x = 0;
    app.touch.cal.max_x = 4095;
    app.touch.cal.min_y = 0;
    app.touch.cal.max_y = 4095;

    set_input_event(&batch[count++], EV_KEY, BTN_TOUCH, 1);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 0);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    set_input_event(&batch[count++], EV_ABS, ABS_X, 4095);
    set_input_event(&batch[count++], EV_ABS, ABS_Y, 4095);
    set_input_event(&batch[count++], EV_SYN, SYN_REPORT, 0);
    PS_CHECK(write(fds[1], batch, count * sizeof(batch[0])) == (ssize_t)(count * sizeof(batch[0])));
    ps_app_touch_poll(&app);
    PS_CHECK(app.touch_count == 2);
    PS_CHECK(app.touch_queue[0].pressed && app.touch_queue[0].x == 0 && app.touch_queue[0].y == 0);
    PS_CHECK(app.touch_queue[0].raw_x == 0 && app.touch_queue[0].raw_y == 0);
    PS_CHECK(app.touch_queue[1].pressed && app.touch_queue[1].x == 799 &&
             app.touch_queue[1].y == 479);
    PS_CHECK(app.touch_queue[1].raw_x == 4095 && app.touch_queue[1].raw_y == 4095);
    PS_CHECK(app.touch_down);
    PS_CHECK(app.last_touch_ms > 0);
    ps_evdev_close(&app.touch);
    close(fds[1]);
}

static void pump_console(ps_app *app, int64_t now) {
    int64_t deadline = ps_now_ms() + 2000;
    ps_app_seed_console(app, true, now);
    while (ps_http_async_active(&app->console_job) && ps_now_ms() < deadline) {
        struct pollfd probe = {app->console_job.fd, ps_http_async_events(&app->console_job), 0};
        (void)poll(&probe, 1, 10);
        ps_app_seed_console(app, true, now);
    }
    PS_CHECK(!ps_http_async_active(&app->console_job));
}

static void pump_kinematics(ps_app *app, int64_t now) {
    int64_t deadline = ps_now_ms() + 2000;
    ps_app_seed_kinematics(app, true, now);
    while (ps_http_async_active(&app->kinematics_job) && ps_now_ms() < deadline) {
        struct pollfd probe = {app->kinematics_job.fd, ps_http_async_events(&app->kinematics_job),
                               0};
        (void)poll(&probe, 1, 10);
        ps_app_seed_kinematics(app, true, now);
    }
    PS_CHECK(!ps_http_async_active(&app->kinematics_job));
}

static void test_console_seed_async(void) {
    char json[4096];
    char response[PS_HTTP_MAX_BODY + 512];
    size_t length = 0;
    int response_length;
    ps_mock_server server;
    ps_app app;
    char base[64];
    int64_t now = ps_now_ms();
    PS_CHECK(ps_fixture_read("gcode_store.json", json, sizeof(json), &length));
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
                               length, json);
    PS_CHECK(response_length > 0 && (size_t)response_length < sizeof(response));
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    init_test_app(&app);
    ps_session_init(&app.session);
    PS_CHECK(ps_session_configure(&app.session, base, "secret-token", NULL) == PS_OK);
    pump_console(&app, now);
    PS_CHECK(app.console_seeded);
    PS_CHECK(app.session.console_count == 3);
    PS_CHECK(strcmp(app.session.console[0], "// Klipper state: Ready") == 0);
    PS_CHECK(strcmp(app.session.console[1], "// Last print complete") == 0);
    PS_CHECK(strcmp(app.session.console[2], "ok") == 0);
    ps_mock_stop(&server);
}

static void test_config_seed_shared(void) {
    static const char cfg[] = "[printer]\nkinematics: corexy\n[input_shaper]\n"
                              "shaper_type_x: mzv\nshaper_freq_x: 41\n";
    char response[256];
    char base[64];
    ps_mock_server server;
    ps_app app;
    int64_t deadline = ps_now_ms() + 2000;
    int length = snprintf(response, sizeof(response),
                          "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n%s", sizeof(cfg) - 1, cfg);
    init_test_app(&app);
    ps_session_init(&app.session);
    if (ps_mock_start(&server, response, (size_t)length, 0, 0) != PS_OK) {
        PS_CHECK(false);
        return;
    }
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_session_configure(&app.session, base, NULL, NULL) == PS_OK);
    PS_CHECK(!ps_app_seed_config(&app, true, ps_now_ms()));
    PS_CHECK(ps_http_async_active(&app.kinematics_job));
    PS_CHECK(!ps_http_async_active(&app.calibration_job));
    bool updated = false;
    while (ps_http_async_active(&app.kinematics_job) && ps_now_ms() < deadline) {
        struct pollfd probe = {app.kinematics_job.fd, ps_http_async_events(&app.kinematics_job), 0};
        (void)poll(&probe, 1, 10);
        updated = ps_app_seed_config(&app, true, ps_now_ms());
    }
    const ps_calibration *cal = ps_session_calibration_get(&app.session);
    PS_CHECK(updated && cal != NULL && cal->shaper_x_valid && cal->shaper_freq_x == 41.0f);
    PS_CHECK(app.kinematics_seeded && strcmp(app.session.kinematics, "CoreXY") == 0);
    PS_CHECK(app.calibration_path == 1 && !app.calibration_shares_job);
    (void)ps_app_seed_config(&app, false, ps_now_ms());
    ps_mock_stop(&server);
}

static void test_kinematics_seed_fallback(void) {
    static const char missing[] =
        "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    static const char cfg[] = "[printer]\nkinematics: corexy\n";
    char response[256];
    int response_length;
    ps_mock_server server;
    ps_app app;
    char base[64];
    int64_t now = ps_now_ms();
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                               "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
                               sizeof(cfg) - 1, cfg);
    PS_CHECK(response_length > 0 && (size_t)response_length < sizeof(response));
    init_test_app(&app);
    ps_session_init(&app.session);
    PS_CHECK(ps_mock_start(&server, missing, sizeof(missing) - 1, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_session_configure(&app.session, base, NULL, NULL) == PS_OK);
    pump_kinematics(&app, now);
    PS_CHECK(!app.kinematics_seeded);
    PS_CHECK(app.kinematics_path == 1);
    PS_CHECK(app.session.kinematics[0] == '\0');
    ps_mock_stop(&server);
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_session_configure(&app.session, base, NULL, NULL) == PS_OK);
    pump_kinematics(&app, now);
    PS_CHECK(app.kinematics_seeded);
    PS_CHECK(app.kinematics_path == 1);
    PS_CHECK(strcmp(app.session.kinematics, "CoreXY") == 0);
    ps_mock_stop(&server);
}

static void test_kinematics_seed_retry(void) {
    static const char missing[] =
        "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    static const char cfg[] = "[printer]\nkinematics: delta\n";
    char response[256];
    int response_length;
    ps_mock_server server;
    ps_app app;
    char base[64];
    int64_t now = ps_now_ms();
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                               "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
                               sizeof(cfg) - 1, cfg);
    PS_CHECK(response_length > 0 && (size_t)response_length < sizeof(response));
    init_test_app(&app);
    ps_session_init(&app.session);
    PS_CHECK(ps_mock_start(&server, missing, sizeof(missing) - 1, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_session_configure(&app.session, base, NULL, NULL) == PS_OK);
    pump_kinematics(&app, now);
    PS_CHECK(app.kinematics_path == 1);
    ps_mock_stop(&server);
    PS_CHECK(ps_mock_start(&server, missing, sizeof(missing) - 1, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_session_configure(&app.session, base, NULL, NULL) == PS_OK);
    pump_kinematics(&app, now);
    PS_CHECK(!app.kinematics_seeded);
    PS_CHECK(app.kinematics_path == 0);
    PS_CHECK(app.kinematics_retry_ms == now + 15000);
    ps_mock_stop(&server);
    ps_app_seed_kinematics(&app, true, now + 14999);
    PS_CHECK(!ps_http_async_active(&app.kinematics_job));
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_session_configure(&app.session, base, NULL, NULL) == PS_OK);
    pump_kinematics(&app, now + 15000);
    PS_CHECK(app.kinematics_seeded);
    PS_CHECK(strcmp(app.session.kinematics, "Delta") == 0);
    ps_mock_stop(&server);
}

static void test_model_sync_preserves_settings(void) {
    ps_ui_model model;
    ps_session session;
    uint64_t sequence = 0;
    int32_t link_seen = -1;
    bool stale_seen = false;
    int64_t now = ps_now_ms();
    memset(&model, 0, sizeof(model));
    ps_session_init(&session);
    session.state = PS_SESSION_LIVE;
    session.status.state = PS_SESSION_LIVE;
    session.status.connected = true;
    session.status.klippy_ready = true;
    session.status.last_message_monotonic_ms = now;
    session.status.last_status_monotonic_ms = now;
    session.snapshot.sequence = 7;
    session.snapshot.updated_monotonic_ms = now;
    session.snapshot.hotend.present = true;
    session.snapshot.hotend.current_c = 201.0f;
    session.snapshot.object_count = 1;
    snprintf(session.snapshot.objects[0], sizeof(session.snapshot.objects[0]), "Benchy");
    session.generation = 9;
    session.control_enabled = true;
    model.font = 3;
    model.motion_speed = 150;
    model.sleep_during_print = true;
    model.ambient_mode = 2;
    model.ambient_brightness = 45;
    model.ambient_content = 1;
    model.ambient_pixel_shift = false;
    model.estop_mode = 2;
    model.touch_lock_hold_ms = 3000;
    model.fault_attention = 3;
    model.log_level = 4;
    model.language = 2;
    model.auto_reconnect = false;
    model.network_timeout = 12;
    model.maint_carbon_h = 11;
    model.maint_nozzle_h = 22;
    model.maint_lube_h = 33;
    model.active_screen = 2;
    model.active_sheet = 2;
    model.sheet_offsets_milli[0] = -40;
    model.sheet_offsets_milli[1] = 5;
    model.sheet_offsets_milli[2] = -20;
    model.sheet_offsets_milli[3] = 25;
    model.mpc_fan_breakpoints = 5;
    model.mpc_ambient_sensor = true;
    model.usb_present = true;
    snprintf(model.usb_mount, sizeof(model.usb_mount), "/media/usb");
    model.usb_file_count = 1;
    snprintf(model.usb_files[0].name, sizeof(model.usb_files[0].name), "usb.gcode");
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(model.snap.hotend.current_c == 201.0f);
    PS_CHECK(model.font == 3);
    PS_CHECK(model.motion_speed == 150);
    PS_CHECK(model.sleep_during_print);
    PS_CHECK(model.ambient_mode == 2);
    PS_CHECK(model.ambient_brightness == 45);
    PS_CHECK(model.ambient_content == 1);
    PS_CHECK(!model.ambient_pixel_shift);
    PS_CHECK(model.estop_mode == 2);
    PS_CHECK(model.touch_lock_hold_ms == 3000);
    PS_CHECK(model.fault_attention == 3);
    PS_CHECK(model.log_level == 4);
    PS_CHECK(model.language == 2);
    PS_CHECK(!model.auto_reconnect);
    PS_CHECK(model.network_timeout == 12);
    PS_CHECK(model.maint_carbon_h == 11);
    PS_CHECK(model.maint_nozzle_h == 22);
    PS_CHECK(model.maint_lube_h == 33);
    PS_CHECK(model.active_screen == 2);
    PS_CHECK(model.active_sheet == 2);
    PS_CHECK(model.sheet_offsets_milli[0] == -40);
    PS_CHECK(model.sheet_offsets_milli[1] == 5);
    PS_CHECK(model.sheet_offsets_milli[2] == -20);
    PS_CHECK(model.sheet_offsets_milli[3] == 25);
    PS_CHECK(model.mpc_fan_breakpoints == 5);
    PS_CHECK(model.mpc_ambient_sensor);
    PS_CHECK(model.usb_present);
    PS_CHECK(strcmp(model.usb_mount, "/media/usb") == 0);
    PS_CHECK(model.usb_file_count == 1);
    PS_CHECK(strcmp(model.usb_files[0].name, "usb.gcode") == 0);
    PS_CHECK(model.generation == 9);
    PS_CHECK(model.object_count == 1);
    PS_CHECK(strcmp(model.objects[0], "Benchy") == 0);
    session.snapshot.sequence++;
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(model.object_count == 1);
    PS_CHECK(strcmp(model.objects[0], "Benchy") == 0);
    PS_CHECK(model.usb_present);
    PS_CHECK(strcmp(model.usb_mount, "/media/usb") == 0);
    PS_CHECK(model.usb_file_count == 1);
    PS_CHECK(strcmp(model.usb_files[0].name, "usb.gcode") == 0);
}

static void test_model_sync_klippy_state(void) {
    ps_ui_model model;
    ps_session session;
    uint64_t sequence = 0;
    int32_t link_seen = -1;
    bool stale_seen = false;
    int64_t now = ps_now_ms();
    memset(&model, 0, sizeof(model));
    ps_session_init(&session);
    session.state = PS_SESSION_LIVE;
    session.status.state = PS_SESSION_LIVE;
    session.status.connected = true;
    session.status.klippy_ready = true;
    session.status.last_message_monotonic_ms = now;
    session.status.last_status_monotonic_ms = now;
    session.snapshot.sequence = 12;
    session.snapshot.updated_monotonic_ms = now;
    snprintf(session.server.klippy_state, sizeof(session.server.klippy_state), "shutdown");
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(strcmp(model.klippy_state, "shutdown") == 0);
    PS_CHECK(model.klippy_shutdown);

    /* Klippy state changes must reach the UI without a new snapshot sequence. */
    snprintf(session.server.klippy_state, sizeof(session.server.klippy_state), "Ready");
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(strcmp(model.klippy_state, "Ready") == 0);
    PS_CHECK(!model.klippy_shutdown);

    /* Snapshot rebuilds preserve the klippy fields and case-insensitive match. */
    snprintf(session.server.klippy_state, sizeof(session.server.klippy_state),
             "Printer is in SHUTDOWN");
    session.snapshot.sequence++;
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(strcmp(model.klippy_state, "Printer is in SHUTDOWN") == 0);
    PS_CHECK(model.klippy_shutdown);

    /* An empty server field must not wipe the retained klippy state on rebuild. */
    session.server.klippy_state[0] = '\0';
    session.snapshot.sequence++;
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(strcmp(model.klippy_state, "Printer is in SHUTDOWN") == 0);
    PS_CHECK(model.klippy_shutdown);
}

static void test_usb_mount_parse(void) {
    static const char *PROC = "rootfs / rootfs rw 0 0\n"
                              "overlay / overlay rw 0 0\n"
                              "/dev/mmcblk0p1 /boot vfat rw 0 0\n"
                              "/dev/sda1 /media/usb vfat rw,nosuid 0 0\n"
                              "/dev/sdb1 /run/media/user/USB exfat rw 0 0\n"
                              "/dev/sdc1 /mnt/usb ntfs3 rw 0 0\n"
                              "/dev/sdd1 /mnt/usb ext4 rw 0 0\n"
                              "/dev/sde1 /media ntfs rw 0 0\n";
    static const char *ONLY_EXT4 = "/dev/sda1 /media/usb ext4 rw 0 0\n";
    static const char *ESCAPED = "/dev/sda1 /media/My\\040USB vfat rw 0 0\n";
    char mount[PS_USB_MOUNT_PATH_MAX];
    PS_CHECK(ps_usb_mount_parse(PROC, strlen(PROC), mount, sizeof(mount)));
    PS_CHECK(strcmp(mount, "/media/usb") == 0);
    PS_CHECK(!ps_usb_mount_parse(ONLY_EXT4, strlen(ONLY_EXT4), mount, sizeof(mount)));
    PS_CHECK(ps_usb_mount_parse(ESCAPED, strlen(ESCAPED), mount, sizeof(mount)));
    PS_CHECK(strcmp(mount, "/media/My USB") == 0);
    {
        const char *line = "/dev/sdb1 /run/media/user/USB exfat rw 0 0\n";
        const char *small = "/dev/sda1 /media/usb vfat rw 0 0\n";
        PS_CHECK(ps_usb_mount_parse(line, strlen(line), mount, sizeof(mount)));
        PS_CHECK(strcmp(mount, "/run/media/user/USB") == 0);
        PS_CHECK(!ps_usb_mount_parse(small, strlen(small), mount, 8));
    }
}

static void test_usb_unmount_rejects(void) {
    char long_path[PS_USB_MOUNT_PATH_MAX + 8];
    PS_CHECK(ps_usb_unmount(NULL) == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("mnt/usb") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/mnt/") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/media") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/tmp/usb") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/mnt/../etc") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/media/usb/../x") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/media/usb/sub/..") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/run/media/a\nb") == PS_ERR_INVALID);
    memset(long_path, 'a', sizeof(long_path));
    memcpy(long_path, "/media/", 7);
    long_path[sizeof(long_path) - 1] = '\0';
    PS_CHECK(ps_usb_unmount(long_path) == PS_ERR_INVALID);
}

static void test_usb_mount_poll(void) {
    ps_usb_mount usb;
    const char *prior = getenv("PICOSCREEN_USB_MOUNT");
    char saved[PS_USB_MOUNT_PATH_MAX];
    bool had_prior = prior != NULL;
    if (had_prior) {
        snprintf(saved, sizeof(saved), "%s", prior);
    }
    ps_usb_mount_init(&usb);
    PS_CHECK(!usb.present);
    PS_CHECK(setenv("PICOSCREEN_USB_MOUNT", "none", 1) == 0);
    PS_CHECK(!ps_usb_mount_poll(&usb));
    PS_CHECK(!usb.present);
    PS_CHECK(setenv("PICOSCREEN_USB_MOUNT", "/media/usb", 1) == 0);
    PS_CHECK(ps_usb_mount_poll(&usb));
    PS_CHECK(usb.present && usb.inserted);
    PS_CHECK(strcmp(usb.mount, "/media/usb") == 0);
    PS_CHECK(!ps_usb_mount_poll(&usb));
    PS_CHECK(!usb.inserted);
    PS_CHECK(setenv("PICOSCREEN_USB_MOUNT", "/run/media/usb2", 1) == 0);
    PS_CHECK(ps_usb_mount_poll(&usb));
    PS_CHECK(usb.present && !usb.inserted);
    PS_CHECK(strcmp(usb.mount, "/run/media/usb2") == 0);
    PS_CHECK(setenv("PICOSCREEN_USB_MOUNT", "none", 1) == 0);
    PS_CHECK(ps_usb_mount_poll(&usb));
    PS_CHECK(!usb.present && !usb.inserted);
    PS_CHECK(!ps_usb_mount_poll(&usb));
    if (had_prior) {
        PS_CHECK(setenv("PICOSCREEN_USB_MOUNT", saved, 1) == 0);
    } else {
        PS_CHECK(unsetenv("PICOSCREEN_USB_MOUNT") == 0);
    }
}

static void test_usb_list_async(void) {
    char json[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    size_t length = 0;
    int response_length;
    ps_mock_server server;
    ps_app_options options;
    ps_app_usb usb;
    ps_ui_model model;
    char base[64];
    int64_t deadline;
    PS_CHECK(ps_fixture_read("files_list.json", json, sizeof(json), &length));
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
                               length, json);
    PS_CHECK(response_length > 0 && (size_t)response_length < sizeof(response));
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    memset(&options, 0, sizeof(options));
    ps_settings_defaults(&options.settings);
    snprintf(options.url, sizeof(options.url), "%s", base);
    memset(&model, 0, sizeof(model));
    model.usb_present = true;
    snprintf(model.usb_mount, sizeof(model.usb_mount), "/media/usb");
    ps_app_usb_init(&usb, &options, true);
    PS_CHECK(usb.enabled);
    deadline = ps_now_ms() + 2000;
    while (!usb.have_list && ps_now_ms() < deadline) {
        int fd;
        (void)ps_app_usb_step(&usb, &model, true, ps_now_ms());
        fd = ps_app_usb_fd(&usb);
        if (fd >= 0) {
            struct pollfd probe = {fd, ps_app_usb_events(&usb), 0};
            (void)poll(&probe, 1, 10);
        }
    }
    PS_CHECK(usb.have_list);
    PS_CHECK(model.usb_file_count == 4);
    PS_CHECK(strcmp(model.usb_files[0].name, "Voron_StealthBurner_Main.gcode") == 0);
    memset(model.usb_files, 0, sizeof(model.usb_files));
    model.usb_file_count = 0;
    PS_CHECK(ps_app_usb_reapply(&usb, &model));
    PS_CHECK(model.usb_file_count == 4);
    model.usb_present = false;
    PS_CHECK(ps_app_usb_step(&usb, &model, true, ps_now_ms()));
    PS_CHECK(model.usb_file_count == 0);
    PS_CHECK(!usb.have_list);
    PS_CHECK(!ps_app_usb_reapply(&usb, &model));
    ps_app_usb_close(&usb);
    ps_mock_stop(&server);
    {
        static const char *UNAUTHORIZED = "HTTP/1.1 401 Unauthorized\r\nContent-Length: 0\r\n\r\n";
        int64_t start;
        PS_CHECK(ps_mock_start(&server, UNAUTHORIZED, strlen(UNAUTHORIZED), 0, 0) == PS_OK);
        ps_mock_url(&server, base, sizeof(base));
        snprintf(options.url, sizeof(options.url), "%s", base);
        memset(&model, 0, sizeof(model));
        model.usb_present = true;
        ps_app_usb_init(&usb, &options, true);
        start = ps_now_ms();
        deadline = start + 2000;
        while (ps_now_ms() < deadline) {
            int fd;
            bool changed = ps_app_usb_step(&usb, &model, true, ps_now_ms());
            PS_CHECK(!changed);
            if (!usb.have_list && usb.next_list_ms > start && !ps_http_async_active(&usb.job) &&
                usb.next_list_ms > ps_now_ms()) {
                break;
            }
            fd = ps_app_usb_fd(&usb);
            if (fd >= 0) {
                struct pollfd probe = {fd, ps_app_usb_events(&usb), 0};
                (void)poll(&probe, 1, 10);
            }
        }
        PS_CHECK(!usb.have_list);
        PS_CHECK(model.usb_file_count == 0);
        PS_CHECK(usb.next_list_ms > start);
        ps_app_usb_close(&usb);
        ps_mock_stop(&server);
    }
}

static void test_files_history_async(void) {
    char json[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    size_t length = 0;
    int response_length;
    ps_mock_server server;
    ps_app_options options;
    ps_app_files files;
    ps_ui_model model;
    char base[64];
    int64_t deadline;
    PS_CHECK(ps_fixture_read("history.json", json, sizeof(json), &length));
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
                               length, json);
    PS_CHECK(response_length > 0 && (size_t)response_length < sizeof(response));
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    memset(&options, 0, sizeof(options));
    ps_settings_defaults(&options.settings);
    snprintf(options.url, sizeof(options.url), "%s", base);
    memset(&model, 0, sizeof(model));
    ps_app_files_init(&files, &options, true);
    files.have_list = true;
    files.next_list_ms = INT64_MAX;
    files.thumbnails = false;
    deadline = ps_now_ms() + 2000;
    while (!files.have_history && ps_now_ms() < deadline) {
        int fd;
        (void)ps_app_files_step(&files, &model, true, ps_now_ms());
        fd = ps_app_files_fd(&files);
        if (fd >= 0) {
            struct pollfd probe = {fd, ps_app_files_events(&files), 0};
            (void)poll(&probe, 1, 10);
        }
    }
    PS_CHECK(files.have_history);
    PS_CHECK(model.history_count == 2);
    PS_CHECK(strcmp(model.history[0].name, "old.gcode") == 0);
    PS_CHECK(strcmp(model.history[0].status, "completed") == 0);
    PS_CHECK(model.history[0].minutes == 60);
    PS_CHECK(model.history[0].grams > 29.9f && model.history[0].grams < 30.1f);
    memset(model.history, 0, sizeof(model.history));
    model.history_count = 0;
    PS_CHECK(ps_app_files_reapply(&files, &model));
    PS_CHECK(model.history_count == 2);
    ps_app_files_close(&files);
    ps_mock_stop(&server);
}

static int file_server_start(ps_app_files *files, ps_ui_model *model) {
    ps_app_options options = {0};
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t address_length = sizeof(address);
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    PS_CHECK(listener >= 0);
    if (listener < 0)
        return -1;
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(listener, 4) != 0 ||
        getsockname(listener, (struct sockaddr *)&address, &address_length) != 0) {
        PS_CHECK(false);
        close(listener);
        return -1;
    }
    memset(model, 0, sizeof(*model));
    model->caps.flags = PS_CAP_CAMERA;
    snprintf(options.url, sizeof(options.url), "http://127.0.0.1:%u",
             (unsigned)ntohs(address.sin_port));
    ps_settings_defaults(&options.settings);
    ps_app_files_init(files, &options, true);
    return listener;
}

static int file_request(int listener, ps_app_files *files, ps_ui_model *model, int64_t now,
                        const char *path) {
    char request[1024] = {0};
    char want[256];
    struct pollfd probe = {listener, POLLIN, 0};
    (void)ps_app_files_step(files, model, true, now);
    (void)ps_app_files_step(files, model, true, now);
    if (poll(&probe, 1, 200) != 1) {
        PS_CHECK(false);
        return -1;
    }
    int client = accept(listener, NULL, NULL);
    if (client < 0) {
        PS_CHECK(false);
        return -1;
    }
    probe = (struct pollfd){client, POLLIN, 0};
    ssize_t length = poll(&probe, 1, 200) == 1 ? recv(client, request, sizeof(request) - 1, 0) : -1;
    snprintf(want, sizeof(want), "GET %s HTTP/1.1\r\n", path);
    PS_CHECK(length > 0 && strncmp(request, want, strlen(want)) == 0);
    return client;
}

static void file_reply(int client, const char *body, size_t length) {
    char header[128];
    if (client < 0)
        return;
    int n = snprintf(header, sizeof(header),
                     "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", length);
    PS_CHECK(send(client, header, (size_t)n, MSG_NOSIGNAL) == n);
    PS_CHECK(send(client, body, length, MSG_NOSIGNAL) == (ssize_t)length);
    close(client);
}

static void file_exchange(int listener, ps_app_files *files, ps_ui_model *model, int64_t now,
                          const char *path, const char *body, size_t length) {
    int client = file_request(listener, files, model, now, path);
    file_reply(client, body, length);
    uint8_t kind = files->kind;
    for (unsigned i = 0; i < 10 && kind != PS_APP_FILES_IDLE && files->kind == kind; i++) {
        struct pollfd probe = {ps_app_files_fd(files), ps_app_files_events(files), 0};
        (void)poll(&probe, 1, 20);
        (void)ps_app_files_step(files, model, true, now);
    }
    PS_CHECK(files->kind != kind || kind == PS_APP_FILES_IDLE);
}

static void no_file_request(int listener, ps_app_files *files, ps_ui_model *model, int64_t now) {
    struct pollfd probe = {listener, POLLIN, 0};
    (void)ps_app_files_step(files, model, true, now);
    PS_CHECK(files->kind == PS_APP_FILES_IDLE);
    PS_CHECK(poll(&probe, 1, 0) == 0);
}

#define FILE_LIST_PATH "/server/files/list?root=gcodes"
#define META_A_PATH "/server/files/metadata?filename=a.gcode"
#define META_B_PATH "/server/files/metadata?filename=b.gcode"
#define THUMB_PATH "/server/files/gcodes/.thumbs/shared.png"

static const char meta_a[] =
    "{\"result\":{\"estimated_time\":180,\"filament_weight_total\":2.5,\"filament_type\":\"PLA\","
    "\"thumbnails\":[{\"relative_path\":\".thumbs/shared.png\"}]}}";
static const char meta_b[] =
    "{\"result\":{\"estimated_time\":420,\"filament_weight_total\":6,\"filament_type\":\"PETG\"}}";

static void test_file_retry_and_versions(void) {
    static const char initial[] = "{\"result\":[{\"path\":\"a.gcode\",\"size\":100,\"modified\":2},"
                                  "{\"path\":\"b.gcode\",\"size\":200,\"modified\":1}]}";
    static const char reordered[] =
        "{\"result\":[{\"path\":\"b.gcode\",\"size\":200,\"modified\":1},"
        "{\"path\":\"a.gcode\",\"size\":100,\"modified\":2}]}";
    static const char removed[] =
        "{\"result\":[{\"path\":\"b.gcode\",\"size\":200,\"modified\":1}]}";
    static const char replacement[] =
        "{\"result\":[{\"path\":\"b.gcode\",\"size\":200,\"modified\":1},"
        "{\"path\":\"a.gcode\",\"size\":101,\"modified\":2}]}";
    char png[4096];
    size_t png_length = 0;
    ps_app_files files;
    ps_ui_model model;
    int listener = file_server_start(&files, &model);
    if (listener < 0)
        return;
    PS_CHECK(ps_fixture_read("thumb_valid.png", png, sizeof(png), &png_length));
    model.thumbnails = true;
    file_exchange(listener, &files, &model, 0, FILE_LIST_PATH, "{}", 2);
    PS_CHECK(!files.have_list);
    no_file_request(listener, &files, &model, 0);
    no_file_request(listener, &files, &model, 1999);
    file_exchange(listener, &files, &model, 2000, FILE_LIST_PATH, initial, strlen(initial));
    PS_CHECK(model.file_count == 2);
    file_exchange(listener, &files, &model, 2001, META_A_PATH, meta_a, strlen(meta_a));
    file_exchange(listener, &files, &model, 2001, THUMB_PATH, png, png_length);
    file_exchange(listener, &files, &model, 4002, META_B_PATH, meta_b, strlen(meta_b));
    PS_CHECK(model.files[0].minutes == 3 && model.files[1].minutes == 7);
    PS_CHECK(model.files[0].grams == 2.5f && strcmp(model.files[0].filament_type, "PLA") == 0);
    char original_key[PS_FILE_THUMB_MAX];
    snprintf(original_key, sizeof(original_key), "%s", model.files[0].thumbnail);
#if PS_THUMB_SLOTS > 0
    PS_CHECK(original_key[0] != '\0');
#endif
    no_file_request(listener, &files, &model, 16999);
    file_exchange(listener, &files, &model, 17000, FILE_LIST_PATH, initial, strlen(initial));
    no_file_request(listener, &files, &model, 17200);
    ps_app_files_note_dirty(&files, PS_SESSION_DIRTY_FILES);
    file_exchange(listener, &files, &model, 17200, FILE_LIST_PATH, initial, strlen(initial));
    no_file_request(listener, &files, &model, 17250);
    PS_CHECK(model.files[0].minutes == 3 && model.files[0].grams == 2.5f);
    PS_CHECK(strcmp(model.files[0].thumbnail, original_key) == 0);
    ps_app_files_note_dirty(&files, PS_SESSION_DIRTY_FILES);
    file_exchange(listener, &files, &model, 17300, FILE_LIST_PATH, reordered, strlen(reordered));
    no_file_request(listener, &files, &model, 17350);
    PS_CHECK(model.files[0].minutes == 3 && model.files[1].minutes == 7);
    ps_app_files_note_dirty(&files, PS_SESSION_DIRTY_FILES);
    file_exchange(listener, &files, &model, 17400, FILE_LIST_PATH, replacement,
                  strlen(replacement));
    PS_CHECK(model.files[0].minutes == 0 && model.files[0].thumbnail[0] == '\0');
    PS_CHECK(model.files[1].minutes == 7);
    file_exchange(listener, &files, &model, 17401, META_A_PATH, meta_a, strlen(meta_a));
    file_exchange(listener, &files, &model, 17401, THUMB_PATH, png, png_length);
    if (original_key[0] != '\0') {
        PS_CHECK(model.files[0].thumbnail[0] != '\0');
        PS_CHECK(strcmp(model.files[0].thumbnail, original_key) != 0);
    }
    ps_app_files_note_dirty(&files, PS_SESSION_DIRTY_FILES);
    file_exchange(listener, &files, &model, 17600, FILE_LIST_PATH, removed, strlen(removed));
    PS_CHECK(model.file_count == 1 && model.files[0].minutes == 7);
    ps_app_files_note_dirty(&files, PS_SESSION_DIRTY_FILES);
    file_exchange(listener, &files, &model, 17800, FILE_LIST_PATH, replacement,
                  strlen(replacement));
    PS_CHECK(model.files[0].minutes == 0 && model.files[1].minutes == 7);
    file_exchange(listener, &files, &model, 19802, META_A_PATH, meta_a, strlen(meta_a));
    ps_app_files_close(&files);
    close(listener);
}

static void test_current_file_and_thumbnail_setting(void) {
    char png[4096];
    size_t png_length = 0;
    ps_app_files files;
    ps_ui_model model;
    int listener = file_server_start(&files, &model);
    if (listener < 0)
        return;
    PS_CHECK(ps_fixture_read("thumb_valid.png", png, sizeof(png), &png_length));
    file_exchange(listener, &files, &model, 0, FILE_LIST_PATH, "{\"result\":[]}", 13);
    model.snap.state = PS_PRINT_PRINTING;
    snprintf(model.snap.filename, sizeof(model.snap.filename), "a.gcode");
    int stale = file_request(listener, &files, &model, 1, META_A_PATH);
    snprintf(model.snap.filename, sizeof(model.snap.filename), "b.gcode");
    file_reply(stale, meta_a, strlen(meta_a));
    file_exchange(listener, &files, &model, 2, META_B_PATH, meta_b, strlen(meta_b));
    PS_CHECK(model.current_meta_valid && model.current_estimated_s == 420);
    snprintf(model.snap.filename, sizeof(model.snap.filename), "a.gcode");
    (void)ps_app_files_reapply(&files, &model);
    PS_CHECK(!model.current_meta_valid && model.current_estimated_s == 0);
    model.thumbnails = true;
    stale = file_request(listener, &files, &model, 3, META_A_PATH);
    model.thumbnails = false;
    file_reply(stale, meta_a, strlen(meta_a));
    (void)ps_app_files_step(&files, &model, true, 4);
    PS_CHECK(model.current_meta_valid && model.current_estimated_s == 180);
    no_file_request(listener, &files, &model, 5);
    model.thumbnails = true;
    stale = file_request(listener, &files, &model, 6, THUMB_PATH);
    model.thumbnails = false;
    (void)ps_app_files_step(&files, &model, true, 7);
    if (stale >= 0)
        close(stale);
    PS_CHECK(model.current_meta_valid && model.current_thumbnail[0] == '\0');
    no_file_request(listener, &files, &model, 8);
    model.thumbnails = true;
    stale = file_request(listener, &files, &model, 9, THUMB_PATH);
    snprintf(model.snap.filename, sizeof(model.snap.filename), "b.gcode");
    file_reply(stale, png, png_length);
    file_exchange(listener, &files, &model, 10, META_B_PATH, meta_b, strlen(meta_b));
    PS_CHECK(model.current_estimated_s == 420 && model.current_thumbnail[0] == '\0');
    snprintf(model.snap.filename, sizeof(model.snap.filename), "a.gcode");
    file_exchange(listener, &files, &model, 11, META_A_PATH, meta_a, strlen(meta_a));
    stale = file_request(listener, &files, &model, 12, THUMB_PATH);
    model.snap.filename[0] = '\0';
    file_reply(stale, png, png_length);
    no_file_request(listener, &files, &model, 13);
    PS_CHECK(!model.current_meta_valid && model.current_estimated_s == 0 &&
             model.current_thumbnail[0] == '\0');
    snprintf(model.snap.filename, sizeof(model.snap.filename), "a.gcode");
    file_exchange(listener, &files, &model, 14, META_A_PATH, meta_a, strlen(meta_a));
    file_exchange(listener, &files, &model, 15, THUMB_PATH, png, png_length);
#if PS_THUMB_SLOTS > 0
    PS_CHECK(model.current_thumbnail[0] != '\0');
#endif
    model.thumbnails = false;
    no_file_request(listener, &files, &model, 16);
    PS_CHECK(model.current_meta_valid && model.current_estimated_s == 180 &&
             model.current_thumbnail[0] == '\0');
    model.snap.filename[0] = '\0';
    no_file_request(listener, &files, &model, 17);
    PS_CHECK(!model.current_meta_valid && model.current_estimated_s == 0 &&
             model.current_filament_g == 0.0f && model.current_thumbnail[0] == '\0');
    ps_app_files_close(&files);
    close(listener);
}

static void test_headless_bench(void) {
    ps_app_options options;
    memset(&options, 0, sizeof(options));
    ps_settings_defaults(&options.settings);
    snprintf(options.layout_path, sizeof(options.layout_path), "%s", PS_LAYOUT_DEFAULT_PATH);
    options.width = 480;
    options.height = 320;
    options.rotation = 0;
    options.read_only = true;
    options.bench_seconds = 2;
    PS_CHECK(ps_app_run(&options) == PS_OK);
}

int main(void) {
    test_touch_rotations();
    test_fbdev_rgb565();
    test_fbdev_argb32();
    test_fbdev_argb32_alpha();
    test_fbdev_memory_overflow();
    test_fbdev_set_rotation_live();
    test_evdev_set_rotation_live();
    test_evdev_calibration_bounds();
    test_evdev_calibration_sample();
    test_evdev_mt_positions_preferred();
    test_evdev_btn_touch_release_clears_slots();
    test_evdev_multi_sample();
    test_evdev_syn_dropped();
    test_evdev_eof_and_open_failure();
    test_app_touch_calibration_apply();
    test_evdev_fast_tap_fifo();
    test_evdev_press_move_release_deadzone();
    test_evdev_queue_overflow_preserves_release();
    test_touch_poll_drains_all();
    test_fbdev_rotation();
    test_power_set_auto_sleep();
    test_backlight_and_power();
    test_http_async();
    test_adaptive_tick_and_dark();
    test_display_ambient_modes();
    test_console_seed_async();
    test_config_seed_shared();
    test_kinematics_seed_fallback();
    test_kinematics_seed_retry();
    test_model_sync_preserves_settings();
    test_model_sync_klippy_state();
    test_usb_mount_parse();
    test_usb_unmount_rejects();
    test_usb_mount_poll();
    test_usb_list_async();
    test_files_history_async();
    test_file_retry_and_versions();
    test_current_file_and_thumbnail_setting();
    test_indev_continue_reading();
    test_headless_bench();
    return ps_test_report("platform");
}
