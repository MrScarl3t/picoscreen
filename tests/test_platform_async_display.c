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

void test_http_async(void) {
    ps_test_server server;
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    ps_http_async job = {.fd = -1};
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

void init_test_app(ps_app *app) {
    memset(app, 0, sizeof(*app));
    app->fb.fd = -1;
    app->touch.fd = -1;
    app->backlight.fd = -1;
    app->files.job.fd = -1;
    app->usb.job.fd = -1;
    ps_usb_mount_init(&app->usb_mount);
    app->seed_job.fd = -1;
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
}

void test_adaptive_tick_and_dark(void) {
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
    app.config_save_due_ms = 20100;
    PS_CHECK(ps_app_poll_timeout(&app, dark, 0, 20000) == 100);
    app.session_ready = true;
    app.session.started = true;
    app.session.state = PS_SESSION_BACKOFF;
    app.session.next_action_ms = 20050;
    PS_CHECK(ps_app_poll_timeout(&app, dark, 0, 20000) == 50);
    app.session_ready = false;
    app.config_save_due_ms = 0;
    app.last_touch_ms = 20001;
    PS_CHECK(!ps_power_touch(&app.power, &bl, true, 20001));
    PS_CHECK(app.power.state == PS_POWER_AWAKE);
    dark = ps_app_display_dark(&app);
    PS_CHECK(!dark);
    PS_CHECK(ps_app_loop_timers_enabled(dark));
    PS_CHECK(ps_app_poll_timeout(&app, dark, UINT32_MAX, 20001) == PS_APP_TOUCH_TICK_MS);
}

void test_display_ambient_modes(void) {
    ps_app app;
    init_test_app(&app);
    PS_CHECK(ps_fbdev_open_memory(&app.fb, 4, 2) == PS_OK);
    if (!app.fb.mem)
        return;
    app.backlight.percent = 100;
    app.model.ambient_brightness = 25;
    ps_power_init(&app.power, 10, 40);
    ps_power_wake(&app.power, &app.backlight, 1000);
    ps_power_step(&app.power, &app.backlight, 20000);
    PS_CHECK(app.power.state == PS_POWER_OFF);

    app.model.ambient_mode = 1; /* black screen */
    app.fb.mem[0] = 0xff;
    PS_CHECK(ps_app_display_dark(&app));
    ps_app_display_power(&app);
    PS_CHECK(app.display_blank_target && !app.fb.blanked && app.fb.mem[0] == 0);
    app.fb.mem[0] = 0xff;
    ps_app_display_power(&app);
    PS_CHECK(app.fb.mem[0] == 0xff);
    PS_CHECK(!ps_overlays_ambient_aod());
    PS_CHECK(app.display_brightness_valid && app.display_brightness == 0);

    app.model.ambient_mode = 2; /* always-on info */
    PS_CHECK(!ps_app_display_dark(&app));
    ps_app_display_power(&app);
    PS_CHECK(ps_overlays_ambient_aod());
    PS_CHECK(!app.display_dark);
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
    ps_fbdev_close(&app.fb);
}

#if PS_TIER_ID >= 3
static int64_t update_deadline;

int64_t __real_ps_app_self_update_deadline(const ps_app_self_update_check *check);

int64_t __wrap_ps_app_self_update_deadline(const ps_app_self_update_check *check) {
    if (check == (const ps_app_self_update_check *)&update_deadline)
        return update_deadline;
    return __real_ps_app_self_update_deadline(check);
}
#endif

void test_poll_wakeups(void) {
    ps_app app = {0};
    const int64_t now = 1000;
    app.bench = true;
    app.session_ready = true;
    app.session.started = true;
    app.config_save_due_ms = 1100;
    PS_CHECK(ps_app_poll_timeout(&app, true, 0, now) == 100);
    app.session.state = PS_SESSION_BACKOFF;
    app.session.next_action_ms = 1090;
    PS_CHECK(ps_app_poll_timeout(&app, true, 0, now) == 90);
    app.session.state = PS_SESSION_DISCOVERING;
    app.session.discovery_deadline_ms = 1080;
    PS_CHECK(ps_app_poll_timeout(&app, true, 0, now) == 80);
    app.session.ws.tx_len = 2;
    app.session.tx_deadline_ms = 1070;
    PS_CHECK(ps_app_poll_timeout(&app, true, 0, now) == 70);
    app.session.awaiting_pong = true;
    app.session.pong_deadline_ms = 1060;
    PS_CHECK(ps_app_poll_timeout(&app, true, 0, now) == 60);
#if PS_TIER_ID >= 3
    app.updates.check = (ps_app_self_update_check *)&update_deadline;
    update_deadline = 1050;
    PS_CHECK(ps_app_poll_timeout(&app, true, 0, now) == 50);
    update_deadline = 1000;
    PS_CHECK(ps_app_poll_timeout(&app, true, 0, now) == 0);
#endif
}
