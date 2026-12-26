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
#include "net/ps_updates_net.h"
#include "ps_test_util.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

ps_err_t ps_app_session_switch(ps_app *app, const char *url);

#include "test_app_switch_internal.h"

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
        (void)ps_app_updates_step(&app->updates, true, false, now, &app->model.updates,
                                  &app->model.power);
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
#if PS_TIER_ID >= 3
    if (kind == UPDATES && strstr(request_line, "/machine/update/status"))
        ps_updates_request_refresh();
#endif
    int peer = receive_request(app, kind, server, now, request_line);
    PS_CHECK(peer >= 0);
    if (peer < 0)
        return;
    PS_CHECK(reply(peer, body, length));
    close(peer);
    step_client(app, kind, now);
#if PS_TIER_ID >= 3
    if (kind == UPDATES)
        PS_CHECK(!ps_app_updates_refreshing(&app->updates));
#endif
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

#if PS_TIER_ID >= 3
void test_power_poll_404(void) {
    static const char missing[] =
        "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    static const char status[] = "{\"result\":{\"version_info\":{}}}";
    static const char power[] =
        "{\"result\":{\"devices\":[{\"device\":\"relay\",\"status\":\"on\"}]}}";
    static const char power_request[] = "GET /machine/device_power/devices ";
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (app == NULL)
        return;
    int server = listen_loopback(app->options.url, sizeof(app->options.url));
    PS_CHECK(server >= 0);
    if (server < 0) {
        free(app);
        return;
    }
    ps_app_updates_init(&app->updates, &app->options, true, &app->startup_resp);
    int64_t now = ps_now_ms();
    exchange(app, UPDATES, server, now, initial_requests[UPDATES], status, sizeof(status) - 1);
    int peer = receive_request(app, UPDATES, server, now, power_request);
    PS_CHECK(peer >= 0);
    if (peer >= 0) {
        PS_CHECK(send(peer, missing, sizeof(missing) - 1, MSG_NOSIGNAL) == sizeof(missing) - 1);
        close(peer);
        step_client(app, UPDATES, now);

        struct pollfd listener = {.fd = server, .events = POLLIN};
        now += 60000;
        peer = receive_request(app, UPDATES, server, now, initial_requests[UPDATES]);
        PS_CHECK(peer >= 0);
        if (peer >= 0) {
            PS_CHECK(reply(peer, status, sizeof(status) - 1));
            close(peer);
            step_client(app, UPDATES, now);
            PS_CHECK(poll(&listener, 1, 0) == 0);
        }
        exchange(app, UPDATES, server, now, initial_requests[UPDATES], status, sizeof(status) - 1);
        PS_CHECK(poll(&listener, 1, 0) == 0);

        (void)ps_app_updates_step(&app->updates, false, false, now, &app->model.updates,
                                  &app->model.power);
        exchange(app, UPDATES, server, now, initial_requests[UPDATES], status, sizeof(status) - 1);
        exchange(app, UPDATES, server, now, power_request, power, sizeof(power) - 1);
        PS_CHECK(app->model.power.count == 1);
    }
    ps_app_updates_close(&app->updates);
    close(server);
    free(app);
}
#endif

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

void test_loopback_switch(void) {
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
            app->model.link_stale = true;
        }
        app->model.usb_present = true;
        snprintf(app->model.usb_mount, sizeof(app->model.usb_mount), "/media/test-usb");
        for (client_kind kind = FILES; kind < CLIENT_COUNT; kind++) {
            held[kind] = receive_request(app, kind, server_a, now, initial_requests[kind]);
            PS_CHECK(held[kind] >= 0);
        }
#if PS_TIER_ID >= 3
        int install_peer = -1;
        if (cycle == 0) {
            const ps_app_update_offer offer = {.port = app->files.url.port,
                                               .policy_path = "/fixture/policy.cfg",
                                               .policy_allowed = true};
            PS_CHECK(ps_app_update_flow_request(&app->update_install, &offer, now) == PS_OK);
            if (poll(&old_listener, 1, 150) == 1)
                install_peer = accept(server_a, NULL, NULL);
            PS_CHECK(install_peer >= 0);
        }
#endif
        PS_CHECK(ps_app_session_switch(app, url_b) == PS_OK);
#if PS_TIER_ID >= 3
        PS_CHECK(app->update_install == NULL);
        if (install_peer >= 0) {
            struct pollfd retired = {.fd = install_peer, .events = POLLIN};
            char byte;
            PS_CHECK(poll(&retired, 1, 150) == 1);
            PS_CHECK(recv(install_peer, &byte, 1, MSG_DONTWAIT) == 0);
            close(install_peer);
        }
#endif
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
            if (cycle == 0) {
                const char changed_status[] =
                    "{\"result\":{\"spoolman_connected\":true,\"spool_id\":333}}";
                int64_t refresh = now + 15000;
                exchange(app, SPOOLS, server_b, refresh, initial_requests[SPOOLS], changed_status,
                         strlen(changed_status));
                int proxy =
                    receive_request(app, SPOOLS, server_b, refresh, "POST /server/spoolman/proxy ");
                PS_CHECK(proxy >= 0);
                if (proxy >= 0)
                    close(proxy);
                step_client(app, SPOOLS, refresh);
                PS_CHECK(app->model.spools.active_id == 333);
                PS_CHECK(app->model.spools.spool_count == 1 &&
                         app->model.spools.spools[0].id == 222);
            }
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
