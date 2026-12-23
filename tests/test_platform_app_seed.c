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
#include "app/ps_app_cli.h"
#include "app/ps_app_internal.h"
#include "app/ps_app_runtime_internal.h"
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

void test_touch_poll_drains_all(void) {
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
    while (ps_http_async_active(&app->seed_job) && ps_now_ms() < deadline) {
        struct pollfd probe = {app->seed_job.fd, ps_http_async_events(&app->seed_job), 0};
        (void)poll(&probe, 1, 10);
        ps_app_seed_console(app, true, now);
    }
    PS_CHECK(!ps_http_async_active(&app->seed_job));
}

static void pump_kinematics(ps_app *app, int64_t now) {
    int64_t deadline = ps_now_ms() + 2000;
    ps_app_seed_kinematics(app, true, now);
    while (ps_http_async_active(&app->seed_job) && ps_now_ms() < deadline) {
        struct pollfd probe = {app->seed_job.fd, ps_http_async_events(&app->seed_job), 0};
        (void)poll(&probe, 1, 10);
        ps_app_seed_kinematics(app, true, now);
    }
    PS_CHECK(!ps_http_async_active(&app->seed_job));
}

void test_console_direction_restart(void) {
    char path[] = "/tmp/picoscreen-console-direction-XXXXXX";
    int fd = mkstemp(path);
    PS_CHECK(fd >= 0);
    if (fd < 0)
        return;

    static const char legacy[] = "[ui]\nlog_level: 3\n";
    PS_CHECK(write(fd, legacy, sizeof(legacy) - 1) == (ssize_t)(sizeof(legacy) - 1));
    PS_CHECK(close(fd) == 0);

    char program[] = "picoscreen";
    char config[] = "--config";
    char *args[] = {program, config, path, NULL};
    ps_app app;
    init_test_app(&app);
    PS_CHECK(ps_app_cli_parse(3, args, &app.options) == PS_OK);
    ps_app_model_apply_settings(&app);
    PS_CHECK(app.model.log_level == 3);
    PS_CHECK(app.model.console_direction == PS_CONSOLE_TOP_TO_BOTTOM);
    ps_app_setting_changed(PS_UI_SETTING_CONSOLE_DIRECTION, PS_CONSOLE_BOTTOM_TO_TOP, &app);
    PS_CHECK(app.model.console_direction == PS_CONSOLE_BOTTOM_TO_TOP);
    PS_CHECK(app.config_dirty);
    PS_CHECK(ps_app_save_config_now(&app));

    init_test_app(&app);
    PS_CHECK(ps_app_cli_parse(3, args, &app.options) == PS_OK);
    ps_app_model_apply_settings(&app);
    PS_CHECK(app.model.console_direction == PS_CONSOLE_BOTTOM_TO_TOP);
    PS_CHECK(app.model.log_level == 3);
    PS_CHECK(unlink(path) == 0);
}

void test_console_seed_async(void) {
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

void test_config_seed_shared(void) {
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
    PS_CHECK(ps_http_async_active(&app.seed_job));
    PS_CHECK(app.seed_owner == PS_SEED_KINEMATICS);
    ps_app_seed_console(&app, true, ps_now_ms());
    PS_CHECK(app.seed_owner == PS_SEED_KINEMATICS && !app.console_seeded);
    bool updated = false;
    while (ps_http_async_active(&app.seed_job) && ps_now_ms() < deadline) {
        struct pollfd probe = {app.seed_job.fd, ps_http_async_events(&app.seed_job), 0};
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

void test_kinematics_seed_fallback(void) {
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

void test_kinematics_seed_retry(void) {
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
    PS_CHECK(!ps_http_async_active(&app.seed_job));
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_session_configure(&app.session, base, NULL, NULL) == PS_OK);
    pump_kinematics(&app, now + 15000);
    PS_CHECK(app.kinematics_seeded);
    PS_CHECK(strcmp(app.session.kinematics, "Delta") == 0);
    ps_mock_stop(&server);
}
