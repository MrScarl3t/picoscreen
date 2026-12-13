/*
 * Purpose: Verifies touch transforms, fbdev conversion, backlight, and bench boot.
 * Ownership: Creates temporary memory framebuffers only; no device access.
 * Threading: Single-threaded; the bench run owns LVGL for its duration.
 * Lifetime: All buffers are closed before main returns.
 * Related: platform headers, app/ps_app.h, tests/ps_test_util.h.
 */
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app/ps_app.h"
#include "config/ps_settings.h"
#include "core/ps_time.h"
#include "layout/ps_layout.h"
#include "net/ps_http_async.h"
#include "net/ps_url.h"
#include "platform/ps_backlight.h"
#include "platform/ps_evdev.h"
#include "platform/ps_fbdev.h"
#include "ps_test_util.h"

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
    test_fbdev_rotation();
    test_backlight_and_power();
    test_http_async();
    test_headless_bench();
    return ps_test_report("platform");
}
