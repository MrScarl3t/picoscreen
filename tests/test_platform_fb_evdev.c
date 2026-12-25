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

void test_touch_rotations(void) {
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

void test_fbdev_rgb565(void) {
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

void test_fbdev_argb32(void) {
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

void test_fbdev_argb32_alpha(void) {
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

void test_fbdev_memory_overflow(void) {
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
    {
        ps_fbdev bad;
        uint8_t row[4] = {0};
        memset(&bad, 0, sizeof(bad));
        bad.fd = STDOUT_FILENO;
        bad.stride = -3200;
        PS_CHECK(!ps_fbdev_pwrite_row(&bad, 0, 0, row, sizeof(row)));
        bad.stride = 0;
        PS_CHECK(!ps_fbdev_pwrite_row(&bad, 0, 0, row, sizeof(row)));
    }
}

void test_fbdev_set_rotation_live(void) {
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

void test_evdev_set_rotation_live(void) {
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

void test_evdev_calibration_bounds(void) {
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
