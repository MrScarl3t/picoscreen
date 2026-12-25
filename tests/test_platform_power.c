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

void test_evdev_eof_and_open_failure(void) {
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

void test_app_touch_calibration_apply(void) {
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

void test_fbdev_rotation(void) {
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

void test_power_set_auto_sleep(void) {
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

void test_backlight_and_power(void) {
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
    ps_power_step(&power, &bl, 24000);
    PS_CHECK(power.state == PS_POWER_OFF);
    ps_power_wake(&power, NULL, 25000);
    PS_CHECK(power.state == PS_POWER_AWAKE && power.last_activity_ms == 25000);
    ps_power_init(&power, 0, 20);
    ps_power_step(&power, &bl, 999999);
    PS_CHECK(power.state == PS_POWER_AWAKE);
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 4, 2, 16, 0) == PS_OK);
    PS_CHECK(!fb.blanked);
    PS_CHECK(!ps_fbdev_set_blank(&fb, true));
    PS_CHECK(!fb.blanked);
    ps_fbdev_close(&fb);
    {
        int saved_stdin = dup(STDIN_FILENO);
        int fds[2] = {-1, -1};
        ps_backlight zeroed_bl;
        ps_fbdev zeroed_fb;
        ps_evdev zeroed_ev;
        memset(&zeroed_bl, 0, sizeof(zeroed_bl));
        memset(&zeroed_fb, 0, sizeof(zeroed_fb));
        memset(&zeroed_ev, 0, sizeof(zeroed_ev));
        PS_CHECK(pipe(fds) == 0);
        if (saved_stdin >= 0 && fds[0] >= 0 && dup2(fds[0], STDIN_FILENO) >= 0) {
            ps_backlight_close(&zeroed_bl);
            ps_fbdev_close(&zeroed_fb);
            ps_evdev_close(&zeroed_ev);
            PS_CHECK(fcntl(STDIN_FILENO, F_GETFD) != -1);
            PS_CHECK(zeroed_bl.fd == -1);
            PS_CHECK(zeroed_fb.fd == -1);
            PS_CHECK(zeroed_ev.fd == -1);
            PS_CHECK(!ps_backlight_set(&zeroed_bl, 50));
            PS_CHECK(fcntl(STDIN_FILENO, F_GETFD) != -1);
            (void)dup2(saved_stdin, STDIN_FILENO);
        }
        if (saved_stdin >= 0)
            close(saved_stdin);
        if (fds[0] >= 0)
            close(fds[0]);
        if (fds[1] >= 0)
            close(fds[1]);
    }
}
