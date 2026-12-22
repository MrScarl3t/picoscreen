/*
 * Purpose: Headless smoke test rendering every view at all five breakpoints.
 * Ownership: Test owns the display and framebuffer; no files are written.
 * Threading: Single-threaded; LVGL initialised once.
 * Lifetime: Malloc per size, freed after each size.
 * Related: ui/ps_ui.h, sim/ps_mock.c, layout/ps_breakpoint.h
 */
#include <arpa/inet.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ps_test_util.h"
#include "test_ui_internal.h"
#include "ui/screens/ps_camera_fetch.h"

#include "ps_camera_test_jpeg.h"

static int open_camera_listener(ps_url *url, bool listening) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t len = sizeof(addr);
    if (fd < 0 || bind(fd, (struct sockaddr *)&addr, len) != 0 ||
        getsockname(fd, (struct sockaddr *)&addr, &len) != 0 || (listening && listen(fd, 2) != 0)) {
        if (fd >= 0)
            close(fd);
        PS_CHECK(false);
        return -1;
    }
    *url = (ps_url){.host = "127.0.0.1", .port = ntohs(addr.sin_port)};
    return fd;
}

static int next_request(ps_camera_fetch *cam, int listener, const char *path) {
    struct pollfd fd = {.fd = listener, .events = POLLIN};
    for (unsigned i = 0; i < 400; i++) {
        if (ps_camera_fetch_step(cam))
            break;
        if (poll(&fd, 1, 2) > 0) {
            int peer = accept(listener, NULL, NULL);
            if (peer < 0)
                break;
            (void)ps_camera_fetch_step(cam);
            struct pollfd request = {.fd = peer, .events = POLLIN};
            char buffer[512] = {0};
            int ready = poll(&request, 1, 100);
            PS_CHECK(ready > 0 && recv(peer, buffer, sizeof(buffer) - 1, 0) > 0);
            char expected[160];
            snprintf(expected, sizeof(expected), "GET %s HTTP/1.1\r\n", path);
            PS_CHECK(strncmp(buffer, expected, strlen(expected)) == 0);
            return peer;
        }
    }
    PS_CHECK(false);
    return -1;
}

static void send_data(int peer, const void *data, size_t length) {
    PS_CHECK(send(peer, data, length, MSG_NOSIGNAL) == (ssize_t)length);
}

static void reply(ps_camera_fetch *cam, int listener, const char *path, const void *body,
                  size_t length) {
    int peer = next_request(cam, listener, path);
    if (peer < 0)
        return;
    char header[100];
    int written = snprintf(header, sizeof(header), "HTTP/1.1 %s\r\nContent-Length: %zu\r\n\r\n",
                           body ? "200 OK" : "404 Not Found", length);
    send_data(peer, header, (size_t)written);
    if (body)
        send_data(peer, body, length);
    close(peer);
}

static void reply_json(ps_camera_fetch *cam, int listener, const char *path, const char *json) {
    reply(cam, listener, path, json, strlen(json));
}

static void finish_frame(ps_camera_fetch *cam, const char *name) {
    bool done = false;
    for (unsigned i = 0; i < 400 && !done; ++i) {
        done = ps_camera_fetch_step(cam);
        if (!done)
            poll(NULL, 0, 2);
    }
    PS_CHECK(done);
    PS_CHECK((ps_camera_fetch_image(cam) != NULL) == (name != NULL));
    if (name) {
        const char *selected = ps_camera_fetch_name(cam);
        PS_CHECK(selected && strcmp(selected, name) == 0);
    } else {
        PS_CHECK(strcmp(ps_camera_fetch_status(cam), "No reachable camera") == 0);
    }
}

static const char native_route[] = "/server/webcams/list";
static const char fluidd_route[] = "/server/database/item?namespace=fluidd&key=cameras";
static const char mainsail_route[] = "/server/database/item?namespace=mainsail&key=webcams";

static int stream_frame(ps_camera_fetch *cam, int media, const char *path, bool chunked) {
    int peer = next_request(cam, media, path);
    if (peer < 0)
        return -1;
    const char mime[] = "--frame\r\nContent-Type: image/jpeg\r\n\r\n";
    const char header[] =
        "HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace; boundary=frame\r\n";
    send_data(peer, header, strlen(header));
    if (chunked) {
        char framing[100];
        int n = snprintf(framing, sizeof(framing), "Transfer-Encoding: chunked\r\n\r\n%zx\r\n",
                         strlen(mime) + sizeof(camera_test_jpeg) - 1);
        send_data(peer, framing, (size_t)n);
    } else {
        send_data(peer, "\r\n", 2);
    }
    send_data(peer, mime, strlen(mime));
    send_data(peer, camera_test_jpeg, sizeof(camera_test_jpeg) - 1);
    if (chunked)
        send_data(peer, "\r\n", 2);
    PS_CHECK(!ps_camera_fetch_step(cam));
    if (chunked)
        send_data(peer, "10000\r\n", 7);
    send_data(peer, camera_test_jpeg + sizeof(camera_test_jpeg) - 1, 1);
    return peer;
}

static void expect_closed(int peer) {
    if (peer < 0)
        return;
    struct pollfd closed = {.fd = peer, .events = POLLIN};
    char byte;
    PS_CHECK(poll(&closed, 1, 100) > 0 && recv(peer, &byte, 1, MSG_DONTWAIT) == 0);
    close(peer);
}

static void check_discovery(void) {
    ps_url printer, media_url, refused_url;
    int moon = open_camera_listener(&printer, true);
    int media = open_camera_listener(&media_url, true);
    int refused = open_camera_listener(&refused_url, false);
    if (moon < 0 || media < 0 || refused < 0)
        goto cleanup;
    char list[768];
    ps_camera_fetch *cam = ps_camera_fetch_create(&printer);
    if (!cam) {
        PS_CHECK(false);
        goto cleanup;
    }
    PS_CHECK(ps_camera_fetch_start(cam, false));
    reply_json(cam, moon, native_route, "{\"result\":{\"webcams\":[]}}");
    snprintf(
        list, sizeof(list),
        "{\"result\":{\"value\":[{\"name\":\"Front\",\"snapshotUrl\":"
        "\"http://LOCALHOST:%u/snapshot?mode=full\"},{\"enabled\":false,\"url\":\"/disabled\"}]}}",
        media_url.port);
    reply_json(cam, moon, fluidd_route, list);
    snprintf(list, sizeof(list),
             "{\"result\":{\"value\":{\"front\":{\"snapshotUrl\":"
             "\"http://localhost:%u/snapshot?mode=full\"},\"side\":{\"streamUrl\":"
             "\"http://localhost:%u/stream\",\"flipX\":true,\"rotate\":90}}}}",
             media_url.port, media_url.port);
    reply_json(cam, moon, mainsail_route, list);
    reply(cam, media, "/snapshot?mode=full", camera_test_jpeg, sizeof(camera_test_jpeg));
    finish_frame(cam, "Front");
    PS_CHECK(ps_camera_fetch_start(cam, true));
    int peer = stream_frame(cam, media, "/stream", true);
    finish_frame(cam, "side");
    PS_CHECK(strcmp(ps_camera_fetch_status(cam), "Stream frame") == 0);
    expect_closed(peer);
    ps_camera_fetch_destroy(cam);

    cam = ps_camera_fetch_create(&printer);
    PS_CHECK(cam && ps_camera_fetch_start(cam, false));
    if (cam) {
        snprintf(list, sizeof(list),
                 "{\"result\":{\"webcams\":[{\"snapshot_url\":\"http://127.0.0.1:%u/down\"},"
                 "{\"name\":\"Ready\",\"snapshot_url\":\"/snapshot\"}]}}",
                 refused_url.port);
        reply_json(cam, moon, native_route, list);
        reply(cam, moon, "/snapshot", camera_test_jpeg, sizeof(camera_test_jpeg));
        finish_frame(cam, "Ready");
        ps_camera_fetch_destroy(cam);
    }
cleanup:
    if (refused >= 0)
        close(refused);
    if (media >= 0)
        close(media);
    if (moon >= 0)
        close(moon);
}

static void check_refused_snapshot(void) {
    ps_url printer, media_url, refused_url;
    int moon = open_camera_listener(&printer, true);
    int media = open_camera_listener(&media_url, true);
    int refused = open_camera_listener(&refused_url, false);
    if (moon >= 0 && media >= 0 && refused >= 0) {
        ps_camera_fetch *cam = ps_camera_fetch_create(&printer);
        PS_CHECK(cam && ps_camera_fetch_start(cam, false));
        if (cam) {
            char list[384];
            snprintf(list, sizeof(list),
                     "{\"result\":{\"webcams\":[{\"name\":\"Stream\","
                     "\"snapshot_url\":\"http://127.0.0.1:%u/snapshot\","
                     "\"stream_url\":\"http://127.0.0.1:%u/stream\"}]}}",
                     refused_url.port, media_url.port);
            reply_json(cam, moon, native_route, list);
            int peer = stream_frame(cam, media, "/stream", false);
            finish_frame(cam, "Stream");
            expect_closed(peer);
            ps_camera_fetch_destroy(cam);
        }
    }
    if (refused >= 0)
        close(refused);
    if (media >= 0)
        close(media);
    if (moon >= 0)
        close(moon);
}

static void check_raw_stream(bool complete, bool oversized) {
    ps_url printer;
    int moon = open_camera_listener(&printer, true);
    if (moon < 0)
        return;
    ps_camera_fetch *cam = ps_camera_fetch_create(&printer);
    PS_CHECK(cam && ps_camera_fetch_start(cam, false));
    if (cam) {
        char list[256];
        snprintf(list, sizeof(list),
                 "{\"result\":{\"webcams\":[{\"snapshot_url\":\"http://127.0.0.1:%u/missing\"}]}}",
                 printer.port);
        reply_json(cam, moon, native_route, list);
        reply(cam, moon, "/missing", NULL, 0);
        snprintf(list, sizeof(list),
                 "{\"result\":{\"value\":{\"raw\":{\"url\":"
                 "\"http://127.0.0.1:%u/stream\"}}}}",
                 printer.port);
        reply_json(cam, moon, fluidd_route, list);
        reply(cam, moon, mainsail_route, NULL, 0);
        int peer = next_request(cam, moon, "/stream");
        if (peer >= 0) {
            const char header[] = "HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\n\r\n";
            send_data(peer, header, strlen(header));
            if (oversized) {
                static const char block[4096];
                send_data(peer, camera_test_jpeg, sizeof(camera_test_jpeg) - 3);
                for (unsigned i = 0; i < 34; ++i)
                    send_data(peer, block, sizeof(block));
            } else {
                send_data(peer, camera_test_jpeg, sizeof(camera_test_jpeg) - (complete ? 0u : 1u));
            }
            if (!complete)
                close(peer);
        }
        finish_frame(cam, complete ? "raw" : NULL);
        if (complete)
            expect_closed(peer);
        ps_camera_fetch_destroy(cam);
    }
    close(moon);
}

void test_camera_discovery(void) {
    check_discovery();
    check_refused_snapshot();
    check_raw_stream(true, false);
    check_raw_stream(false, false);
    check_raw_stream(false, true);
}
