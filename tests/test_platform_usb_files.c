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

static ps_http_response shared_response;

void test_usb_mount_poll(void) {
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
    memset(usb.mount + sizeof("/media/usb"), 'x', sizeof(usb.mount) - sizeof("/media/usb"));
    PS_CHECK(setenv("PICOSCREEN_USB_MOUNT", "/run/media/usb2", 1) == 0);
    PS_CHECK(ps_usb_mount_poll(&usb));
    PS_CHECK(usb.present && !usb.inserted);
    PS_CHECK(strcmp(usb.mount, "/run/media/usb2") == 0);
    char expected[sizeof(usb.mount)] = "/run/media/usb2";
    PS_CHECK(memcmp(usb.mount, expected, sizeof(expected)) == 0);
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

void test_usb_list_async(void) {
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
    ps_app_usb_init(&usb, &options, true, &shared_response);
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
    deadline = usb.next_list_ms;
    (void)ps_app_usb_step(&usb, &model, true, deadline - 1);
    PS_CHECK(!ps_http_async_active(&usb.job));
    PS_CHECK(usb.next_list_ms == deadline);
    memset(model.usb_files, 0, sizeof(model.usb_files));
    model.usb_file_count = 0;
    PS_CHECK(ps_app_usb_reapply(&usb, &model));
    PS_CHECK(model.usb_file_count == 4);
    PS_CHECK(!ps_app_usb_reapply(&usb, &model));
    model.usb_present = false;
    PS_CHECK(ps_app_usb_step(&usb, &model, true, ps_now_ms()));
    PS_CHECK(model.usb_file_count == 0);
    PS_CHECK(!usb.have_list);
    PS_CHECK(usb.next_list_ms == 0);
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
        ps_app_usb_init(&usb, &options, true, &shared_response);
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
        /* A failed initial listing must remain idle until its retry deadline. */
        PS_CHECK(!ps_http_async_active(&usb.job));
        ps_mock_stop(&server);
        PS_CHECK(ps_mock_start(&server, UNAUTHORIZED, strlen(UNAUTHORIZED), 0, 0) == PS_OK);
        usb.url.port = server.port;
        deadline = usb.next_list_ms;
        (void)ps_app_usb_step(&usb, &model, true, deadline - 1);
        PS_CHECK(!ps_http_async_active(&usb.job));
        PS_CHECK(usb.next_list_ms == deadline);
        (void)ps_app_usb_step(&usb, &model, true, deadline);
        PS_CHECK(ps_http_async_active(&usb.job));
        ps_app_usb_close(&usb);
        ps_mock_stop(&server);
    }
}

void test_files_history_async(void) {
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
    ps_app_files_init(&files, &options, true, &shared_response);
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
