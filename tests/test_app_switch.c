/*
 * Purpose: Checks that switching printers resets owned background requests.
 * Ownership: This test owns its app, local socket pairs, and loopback listeners.
 * Threading: Single-threaded and offline.
 * Lifetime: Every test descriptor and app allocation is released before exit.
 * Related: app/ps_app_session.c, net/ps_http_async.c.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app/ps_app_internal.h"
#include "core/ps_time.h"
#include "ps_test_util.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

ps_err_t ps_app_session_switch(ps_app *app, const char *url);

static int attach_job(ps_http_async *job) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0)
        return -1;
    close(pair[1]);
    job->fd = pair[0];
    job->state = PS_HTTP_ASYNC_RECEIVING;
    return pair[0];
}

static void init_app(ps_app *app) {
    ps_settings_defaults(&app->options.settings);
    ps_http_async_reset(&app->console_job);
    ps_http_async_reset(&app->kinematics_job);
    ps_http_async_reset(&app->calibration_job);
    ps_app_files_init(&app->files, &app->options, false);
    ps_app_usb_init(&app->usb, &app->options, false);
#if PS_TIER_ID >= 3
    ps_app_spools_init(&app->spools, &app->options, false);
    ps_app_updates_init(&app->updates, &app->options, false);
#endif
}

static void test_job_descriptors(void) {
    ps_app *app = calloc(1, sizeof(*app));
    int fds[4];
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    fds[0] = attach_job(&app->files.job);
    fds[1] = attach_job(&app->usb.job);
#if PS_TIER_ID >= 3
    fds[2] = attach_job(&app->spools.job);
    fds[3] = attach_job(&app->updates.job);
#else
    fds[2] = fds[3] = -1;
#endif
    app->model.file_count = 1;
    app->model.current_meta_valid = true;
    app->model.thumbnails = true;
    PS_CHECK(ps_app_session_switch(app, "http://127.0.0.1:12345") == PS_OK);
    for (size_t i = 0; i < 4; i++) {
        if (fds[i] >= 0) {
            errno = 0;
            PS_CHECK(fcntl(fds[i], F_GETFD) == -1 && errno == EBADF);
        }
    }
    PS_CHECK(app->files.url.port == 12345 && app->usb.url.port == 12345);
    PS_CHECK(app->model.file_count == 0 && !app->model.current_meta_valid);
    PS_CHECK(app->model.thumbnails);
    PS_CHECK(ps_app_session_switch(app, "http://127.0.0.1:23456") == PS_OK);
    PS_CHECK(app->files.url.port == 23456 && app->usb.url.port == 23456);
#if PS_TIER_ID >= 3
    PS_CHECK(app->spools.url.port == 23456 && app->updates.url.port == 23456);
#endif
    PS_CHECK(ps_app_session_switch(app, "invalid") != PS_OK);
    PS_CHECK(!app->session_ready && !app->files.enabled && !app->usb.enabled);
    ps_ui_intent_set_sink(NULL, NULL);
    free(app);
}

static void test_failed_targets(void) {
    ps_app *app = calloc(1, sizeof(*app));
    char overlong[sizeof(app->options.url) + 1];
    const char *targets[] = {"", overlong, NULL};
    PS_CHECK(app != NULL);
    if (!app)
        return;
    memset(overlong, 'x', sizeof(overlong) - 1);
    overlong[sizeof(overlong) - 1] = '\0';
    init_app(app);
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        int fds[5];
        PS_CHECK(ps_app_session_switch(app, "http://127.0.0.1:12345") == PS_OK);
        PS_CHECK(ps_ui_intent_control());
        fds[0] = attach_job(&app->console_job);
        fds[1] = attach_job(&app->kinematics_job);
        fds[2] = attach_job(&app->calibration_job);
        fds[3] = attach_job(&app->files.job);
        fds[4] = attach_job(&app->usb.job);
        PS_CHECK(ps_app_session_switch(app, targets[i]) == PS_ERR_INVALID);
        PS_CHECK(!app->session_ready && !app->files.enabled && !app->usb.enabled);
        PS_CHECK(!ps_ui_intent_control());
        PS_CHECK(app->options.url[0] == '\0');
        for (size_t j = 0; j < sizeof(fds) / sizeof(fds[0]); ++j) {
            errno = 0;
            PS_CHECK(fds[j] >= 0 && fcntl(fds[j], F_GETFD) == -1 && errno == EBADF);
        }
    }
    snprintf(app->options.url, sizeof(app->options.url), "http://127.0.0.1:23456");
    PS_CHECK(ps_app_session_switch(app, app->options.url) == PS_OK);
    PS_CHECK(app->files.url.port == 23456);
    PS_CHECK(ps_app_session_switch(app, "invalid") == PS_ERR_INVALID);
    free(app);
}

static int listen_loopback(char *url, size_t capacity) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t len = sizeof(addr);
    if (fd < 0)
        return -1;
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(fd, 8) != 0 ||
        getsockname(fd, (struct sockaddr *)&addr, &len) != 0) {
        close(fd);
        return -1;
    }
    snprintf(url, capacity, "http://127.0.0.1:%u", (unsigned)ntohs(addr.sin_port));
    return fd;
}

static unsigned descriptor_count(void) {
    unsigned count = 0;
    DIR *dir = opendir("/proc/self/fd");
    PS_CHECK(dir != NULL);
    if (dir != NULL) {
        while (readdir(dir) != NULL)
            ++count;
        closedir(dir);
    }
    return count;
}

typedef enum client_kind {
    FILES,
    USB,
#if PS_TIER_ID >= 3
    SPOOLS,
    UPDATES,
#endif
    CLIENT_COUNT
} client_kind;

static void step_client(ps_app *app, client_kind client, int64_t now) {
    switch (client) {
    case FILES:
        (void)ps_app_files_step(&app->files, &app->model, true, now);
        break;
    case USB:
        (void)ps_app_usb_step(&app->usb, &app->model, true, now);
        break;
#if PS_TIER_ID >= 3
    case SPOOLS:
        (void)ps_app_spools_step(&app->spools, true, now, &app->model.spools);
        break;
    case UPDATES:
        (void)ps_app_updates_step(&app->updates, true, now, &app->model.updates, &app->model.power);
        break;
#endif
    case CLIENT_COUNT:
        break;
    }
}

static int receive_request(ps_app *app, client_kind kind, int server, int64_t now,
                           const char *request_line) {
    struct pollfd listener = {.fd = server, .events = POLLIN};
    char request[4096] = {0};
    size_t used = 0;
    int fd;
    step_client(app, kind, now);
    if (poll(&listener, 1, 150) != 1)
        return -1;
    fd = accept(server, NULL, NULL);
    if (fd < 0)
        return -1;
    for (unsigned attempt = 0; attempt < 4; attempt++) {
        struct pollfd peer = {.fd = fd, .events = POLLIN};
        ssize_t count;
        step_client(app, kind, now);
        if (poll(&peer, 1, 150) != 1)
            break;
        count = recv(fd, request + used, sizeof(request) - 1 - used, MSG_DONTWAIT);
        if (count <= 0)
            break;
        used += (size_t)count;
        if (strstr(request, "\r\n\r\n") != NULL) {
            PS_CHECK(strncmp(request, request_line, strlen(request_line)) == 0);
            return fd;
        }
    }
    close(fd);
    return -1;
}

static bool reply(int peer, const char *body, size_t length) {
    char response[4096];
    int header = snprintf(response, sizeof(response),
                          "HTTP/1.1 200 OK\r\n"
                          "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                          length);
    if (header <= 0 || (size_t)header + length > sizeof(response))
        return false;
    memcpy(response + header, body, length);
    return send(peer, response, (size_t)header + length, MSG_NOSIGNAL) == header + (ssize_t)length;
}

static void exchange(ps_app *app, client_kind kind, int server, int64_t now,
                     const char *request_line, const char *body, size_t length) {
    int peer = receive_request(app, kind, server, now, request_line);
    PS_CHECK(peer >= 0);
    if (peer < 0)
        return;
    PS_CHECK(reply(peer, body, length));
    close(peer);
    step_client(app, kind, now);
}

static const char *const initial_requests[CLIENT_COUNT] = {
    [FILES] = "GET /server/files/list?root=gcodes ",
    [USB] = "GET /server/files/list?root=usb ",
#if PS_TIER_ID >= 3
    [SPOOLS] = "GET /server/spoolman/status ",
    [UPDATES] = "GET /machine/update/status ",
#endif
};
static const char list_a[] =
    "{\"result\":[{\"path\":\"shared.gcode\",\"size\":111,\"modified\":2}]}";
static const char list_b[] =
    "{\"result\":[{\"path\":\"shared.gcode\",\"size\":222,\"modified\":2}]}";

static uint32_t pixel_checksum(const ps_thumb_view *view) {
    uint32_t checksum = 2166136261u;
    for (size_t i = 0; i < view->data_size; ++i)
        checksum = (checksum ^ view->data[i]) * 16777619u;
    return checksum;
}

static void fetch_preview(ps_app *app, int server, int64_t now, const char *fixture,
                          const char *meta) {
    char png[512];
    size_t length = 0;
    app->model.caps.flags = PS_CAP_HEATER_BED;
    app->model.thumbnails = true;
    exchange(app, FILES, server, now, "GET /server/files/metadata?filename=shared.gcode ", meta,
             strlen(meta));
    PS_CHECK(ps_fixture_read(fixture, png, sizeof(png), &length));
    if (length > 0)
        exchange(app, FILES, server, now, "GET /server/files/gcodes/.thumbs/shared.png ", png,
                 length);
}

static void test_loopback_switch(void) {
    static const char meta_a[] = "{\"result\":{\"estimated_time\":180,\"thumbnails\":["
                                 "{\"relative_path\":\".thumbs/shared.png\"}]}}";
    static const char meta_b[] = "{\"result\":{\"estimated_time\":420,\"thumbnails\":["
                                 "{\"relative_path\":\".thumbs/shared.png\"}]}}";
    char url_a[64], url_b[64], key_a[PS_UI_THUMB_MAX];
    int server_a = listen_loopback(url_a, sizeof(url_a));
    int server_b = listen_loopback(url_b, sizeof(url_b));
    ps_app *app = calloc(1, sizeof(*app));
    ps_thumb_cache *cache = ps_ui_thumb_cache();
    ps_thumb_view old_view = {0};
    uint32_t old_pixels = 0;
    bool retained = false;
    PS_CHECK(server_a >= 0 && server_b >= 0 && app != NULL);
    if (server_a < 0 || server_b < 0 || app == NULL)
        goto cleanup;

    init_app(app);
    unsigned baseline = descriptor_count();
    for (unsigned cycle = 0; cycle < 3; ++cycle) {
        int64_t now = ps_now_ms();
        int held[CLIENT_COUNT];
        struct pollfd old_listener = {.fd = server_a, .events = POLLIN};
        PS_CHECK(ps_app_session_switch(app, url_a) == PS_OK);
        if (cycle == 0 && ps_thumb_cache_enabled(cache)) {
            exchange(app, FILES, server_a, now, initial_requests[FILES], list_a, strlen(list_a));
            fetch_preview(app, server_a, now, "thumb_valid.png", meta_a);
            snprintf(key_a, sizeof(key_a), "%s", app->model.files[0].thumbnail);
            retained = ps_thumb_cache_retain(cache, key_a, &old_view);
            PS_CHECK(retained);
            if (retained)
                old_pixels = pixel_checksum(&old_view);
            now += 15000;
        }
        app->model.usb_present = true;
        snprintf(app->model.usb_mount, sizeof(app->model.usb_mount), "/media/test-usb");
        for (client_kind kind = FILES; kind < CLIENT_COUNT; kind++) {
            held[kind] = receive_request(app, kind, server_a, now, initial_requests[kind]);
            PS_CHECK(held[kind] >= 0);
        }

        PS_CHECK(ps_app_session_switch(app, url_b) == PS_OK);
        PS_CHECK(app->model.file_count == 0 && app->model.usb_file_count == 0);
        PS_CHECK(app->model.usb_present);
        PS_CHECK(strcmp(app->model.usb_mount, "/media/test-usb") == 0);
        for (client_kind kind = FILES; kind < CLIENT_COUNT; kind++) {
            int fd = held[kind];
            if (fd >= 0) {
                char byte;
                struct pollfd retired = {.fd = fd, .events = POLLIN};
                PS_CHECK(poll(&retired, 1, 150) == 1);
                PS_CHECK(recv(fd, &byte, 1, MSG_DONTWAIT) == 0);
                (void)reply(fd, list_a, strlen(list_a));
                close(fd);
            }
        }
        exchange(app, FILES, server_b, now, initial_requests[FILES], list_b, strlen(list_b));
        exchange(app, USB, server_b, now, initial_requests[USB], list_b, strlen(list_b));
        PS_CHECK(app->model.file_count == 1 && app->model.files[0].size == 222);
        PS_CHECK(app->model.usb_file_count == 1 && app->model.usb_files[0].size == 222);
#if PS_TIER_ID >= 3
        {
            const char spool_status[] =
                "{\"result\":{\"spoolman_connected\":true,\"spool_id\":222}}";
            const char spool_list[] = "{\"result\":[{\"id\":222}]}";
            const char update[] = "{\"result\":{\"version_info\":{\"B\":{\"version\":\"1\"}}}}";
            const char power[] =
                "{\"result\":{\"devices\":[{\"device\":\"B\",\"status\":\"on\"}]}}";
            exchange(app, SPOOLS, server_b, now, initial_requests[SPOOLS], spool_status,
                     strlen(spool_status));
            exchange(app, SPOOLS, server_b, now, "POST /server/spoolman/proxy ", spool_list,
                     strlen(spool_list));
            exchange(app, UPDATES, server_b, now, initial_requests[UPDATES], update,
                     strlen(update));
            exchange(app, UPDATES, server_b, now, "GET /machine/device_power/devices ", power,
                     strlen(power));
            PS_CHECK(app->model.spools.active_id == 222);
            PS_CHECK(app->model.updates.count == 1);
            PS_CHECK(app->model.power.count == 1 &&
                     strcmp(app->model.power.devices[0].device, "B") == 0);
        }
#endif
        if (cycle == 0 && retained) {
            ps_thumb_view new_view = {0};
            fetch_preview(app, server_b, now, "thumb_alpha.png", meta_b);
            PS_CHECK(app->model.files[0].minutes == 7);
            PS_CHECK(strcmp(key_a, app->model.files[0].thumbnail) != 0);
            PS_CHECK(ps_thumb_cache_get(cache, app->model.files[0].thumbnail, &new_view));
            PS_CHECK(new_view.data != old_view.data);
            PS_CHECK(pixel_checksum(&old_view) == old_pixels);
            PS_CHECK(pixel_checksum(&new_view) != old_pixels);
            ps_thumb_cache_release(cache, &old_view);
            retained = false;
        }
        PS_CHECK(poll(&old_listener, 1, 0) == 0);
        PS_CHECK(descriptor_count() == baseline);
    }
    PS_CHECK(ps_app_session_switch(app, "invalid") != PS_OK);
    PS_CHECK(descriptor_count() == baseline);
cleanup:
    if (retained)
        ps_thumb_cache_release(cache, &old_view);
    if (server_a >= 0)
        close(server_a);
    if (server_b >= 0)
        close(server_b);
    free(app);
}

int main(void) {
    test_job_descriptors();
    test_failed_targets();
    test_loopback_switch();
    return ps_test_report("app_switch");
}
