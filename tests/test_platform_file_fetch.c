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
    ps_app_files_init(files, &options, true, &shared_response);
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

void test_file_retry_and_versions(void) {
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
#if PS_THUMB_SLOTS > 0
    file_exchange(listener, &files, &model, 2001, THUMB_PATH, png, png_length);
#else
    no_file_request(listener, &files, &model, 2001);
#endif
    file_exchange(listener, &files, &model, 4002, META_B_PATH, meta_b, strlen(meta_b));
    PS_CHECK(model.files[0].minutes == 3 && model.files[1].minutes == 7);
    PS_CHECK(model.files[0].grams == 2.5f && strcmp(model.files[0].filament_type, "PLA") == 0);
    char original_key[PS_FILE_THUMB_MAX];
    snprintf(original_key, sizeof(original_key), "%s", model.files[0].thumbnail);
#if PS_THUMB_SLOTS > 0
    PS_CHECK(original_key[0] != '\0');
#else
    PS_CHECK(original_key[0] == '\0' && model.files[0].thumbnail[0] == '\0');
#endif
    model.link_stale = true;
    no_file_request(listener, &files, &model, 16999);
    file_exchange(listener, &files, &model, 17000, FILE_LIST_PATH, initial, strlen(initial));
    model.link_stale = false;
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
#if PS_THUMB_SLOTS > 0
    file_exchange(listener, &files, &model, 17401, THUMB_PATH, png, png_length);
#else
    no_file_request(listener, &files, &model, 17401);
    PS_CHECK(model.files[0].thumbnail[0] == '\0');
#endif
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

void test_file_poll_gating(void) {
    static const char empty_list[] = "{\"result\":[]}";
    ps_app_files files;
    ps_ui_model model;
    int listener = file_server_start(&files, &model);
    if (listener < 0)
        return;

    file_exchange(listener, &files, &model, 0, FILE_LIST_PATH, empty_list, strlen(empty_list));
    PS_CHECK(files.have_list);
    no_file_request(listener, &files, &model, 15000);
    model.link_stale = true;
    file_exchange(listener, &files, &model, 15000, FILE_LIST_PATH, empty_list, strlen(empty_list));

    model.link_stale = false;
    ps_app_files_note_dirty(&files, PS_SESSION_DIRTY_FILES);
    file_exchange(listener, &files, &model, 15001, FILE_LIST_PATH, empty_list, strlen(empty_list));
    no_file_request(listener, &files, &model, 30001);
    (void)ps_app_files_step(&files, &model, false, 30001);
    PS_CHECK(files.kind == PS_APP_FILES_LIST);

    ps_app_files_close(&files);
    close(listener);
}

void test_current_file_and_thumbnail_setting(void) {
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
#if PS_THUMB_SLOTS > 0
    stale = file_request(listener, &files, &model, 6, THUMB_PATH);
#else
    no_file_request(listener, &files, &model, 6);
#endif
    model.thumbnails = false;
    (void)ps_app_files_step(&files, &model, true, 7);
#if PS_THUMB_SLOTS > 0
    if (stale >= 0)
        close(stale);
#endif
    PS_CHECK(model.current_meta_valid && model.current_thumbnail[0] == '\0');
    no_file_request(listener, &files, &model, 8);
    model.thumbnails = true;
#if PS_THUMB_SLOTS > 0
    stale = file_request(listener, &files, &model, 9, THUMB_PATH);
#else
    no_file_request(listener, &files, &model, 9);
#endif
    snprintf(model.snap.filename, sizeof(model.snap.filename), "b.gcode");
#if PS_THUMB_SLOTS > 0
    file_reply(stale, png, png_length);
#endif
    file_exchange(listener, &files, &model, 10, META_B_PATH, meta_b, strlen(meta_b));
    PS_CHECK(model.current_estimated_s == 420 && model.current_thumbnail[0] == '\0');
    snprintf(model.snap.filename, sizeof(model.snap.filename), "a.gcode");
    file_exchange(listener, &files, &model, 11, META_A_PATH, meta_a, strlen(meta_a));
#if PS_THUMB_SLOTS > 0
    stale = file_request(listener, &files, &model, 12, THUMB_PATH);
    model.snap.filename[0] = '\0';
    file_reply(stale, png, png_length);
#else
    model.snap.filename[0] = '\0';
#endif
    no_file_request(listener, &files, &model, 13);
    PS_CHECK(!model.current_meta_valid && model.current_estimated_s == 0 &&
             model.current_thumbnail[0] == '\0');
    snprintf(model.snap.filename, sizeof(model.snap.filename), "a.gcode");
    file_exchange(listener, &files, &model, 14, META_A_PATH, meta_a, strlen(meta_a));
#if PS_THUMB_SLOTS > 0
    file_exchange(listener, &files, &model, 15, THUMB_PATH, png, png_length);
    PS_CHECK(model.current_thumbnail[0] != '\0');
#else
    no_file_request(listener, &files, &model, 15);
    PS_CHECK(model.current_meta_valid && model.current_estimated_s == 180 &&
             model.current_thumbnail[0] == '\0');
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
