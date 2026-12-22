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

#include "lvgl.h"

#include "config/ps_settings.h"
#include "core/ps_budget.h"
#include "ps_test_util.h"
#include "test_ui_internal.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/screens/ps_camera_decode.h"
#include "ui/screens/ps_camera_fetch.h"
#include "ui/screens/ps_modal_camera.h"

static void check_camera_loopback(bool absolute) {
    /* Baseline grayscale 8x8 JPEG with one zero DC coefficient and EOB. */
    static const unsigned char jpeg[] = {
        0xff, 0xd8, 0xff, 0xdb, 0x00, 0x43, 0x00, 1,    1,    1, 1,    1, 1,    1,    1, 1,
        1,    1,    1,    1,    1,    1,    1,    1,    1,    1, 1,    1, 1,    1,    1, 1,
        1,    1,    1,    1,    1,    1,    1,    1,    1,    1, 1,    1, 1,    1,    1, 1,
        1,    1,    1,    1,    1,    1,    1,    1,    1,    1, 1,    1, 1,    1,    1, 1,
        1,    1,    1,    1,    1,    1,    1,    0xff, 0xc0, 0, 11,   8, 0,    8,    0, 8,
        1,    1,    0x11, 0,    0xff, 0xc4, 0,    38,   0,    1, 0,    0, 0,    0,    0, 0,
        0,    0,    0,    0,    0,    0,    0,    0,    0,    0, 0x10, 1, 0,    0,    0, 0,
        0,    0,    0,    0,    0,    0,    0,    0,    0,    0, 0,    0, 0xff, 0xda, 0, 8,
        1,    1,    0,    0,    63,   0,    0x3f, 0xff, 0xd9};
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    PS_CHECK(listener >= 0);
    if (listener < 0)
        return;
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t address_length = sizeof(address);
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) || listen(listener, 2) ||
        getsockname(listener, (struct sockaddr *)&address, &address_length)) {
        PS_CHECK(false);
        close(listener);
        return;
    }
    char route[80] = "/snapshot";
    if (absolute)
        snprintf(route, sizeof(route), "http://127.0.0.1:%u/snapshot", ntohs(address.sin_port));
    char list[320];
    snprintf(list, sizeof(list),
             "{\"result\":{\"webcams\":[{\"enabled\":false,\"snapshot_url\":\"/skip\"},"
             "{\"snapshot_url\":\"http://192.0.2.1/skip\"},{\"snapshot_url\":\"%s\"}]}}",
             route);
    ps_url printer = {.host = "localhost", .port = ntohs(address.sin_port)};
    ps_camera_fetch *cam = ps_camera_fetch_create(&printer);
    PS_CHECK(cam && ps_camera_fetch_start(cam, 0));
    int served = 0;
    bool done = false;
    for (unsigned attempt = 0; cam && !done && attempt < 300; attempt++) {
        done = ps_camera_fetch_step(cam);
        struct pollfd fd = {.fd = listener, .events = POLLIN};
        if (poll(&fd, 1, 2) <= 0)
            continue;
        int peer = accept(listener, NULL, NULL);
        if (peer < 0)
            continue;
        /* Drive client's nonblocking send before receiving the request. */
        (void)ps_camera_fetch_step(cam);
        fd.fd = peer;
        if (poll(&fd, 1, 100) > 0) {
            char query[512] = {0};
            ssize_t n = recv(peer, query, sizeof(query) - 1, 0);
            PS_CHECK(n > 0 &&
                     strstr(query, served ? "GET /snapshot " : "GET /server/webcams/list "));
            char header[100];
            if (served) {
                /* A 36 KiB JPEG comment between SOI and the first table crosses the old cap. */
                static const unsigned char marker[] = {255, 254, 144, 2};
                static const unsigned char comment[36 * 1024];
                int n = snprintf(header, sizeof(header),
                                 "HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\n"
                                 "Transfer-Encoding: chunked\r\n\r\n%zx\r\n",
                                 2 + sizeof(marker) + sizeof(comment));
                PS_CHECK(send(peer, header, (size_t)n, MSG_NOSIGNAL) == n);
                PS_CHECK(send(peer, jpeg, 2, MSG_NOSIGNAL) == 2);
                PS_CHECK(send(peer, marker, sizeof(marker), MSG_NOSIGNAL) == sizeof(marker));
                PS_CHECK(send(peer, comment, sizeof(comment), MSG_NOSIGNAL) == sizeof(comment));
                PS_CHECK(send(peer, "\r\n", 2, MSG_NOSIGNAL) == 2);
                PS_CHECK(!ps_camera_fetch_step(cam));
                n = snprintf(header, sizeof(header), "%zx\r\n", sizeof(jpeg) - 2);
                PS_CHECK(send(peer, header, (size_t)n, MSG_NOSIGNAL) == n);
                PS_CHECK(send(peer, jpeg + 2, sizeof(jpeg) - 2, MSG_NOSIGNAL) == sizeof(jpeg) - 2);
                PS_CHECK(send(peer, "\r\n0\r\n\r\n", 7, MSG_NOSIGNAL) == 7);
            } else {
                size_t length = strlen(list);
                int n = snprintf(header, sizeof(header),
                                 "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n", length);
                PS_CHECK(send(peer, header, (size_t)n, MSG_NOSIGNAL) == n);
                PS_CHECK(send(peer, list, length, MSG_NOSIGNAL) == (ssize_t)length);
            }
            served++;
        }
        close(peer);
    }
    const lv_image_dsc_t *frame = ps_camera_fetch_image(cam);
    PS_CHECK(served == 2 && done && frame);
    if (frame) {
        PS_CHECK(frame->header.cf == LV_COLOR_FORMAT_RGB565 && frame->header.w == PS_CAMERA_TILE);
        PS_CHECK(((const uint16_t *)frame->data)[PS_CAMERA_TILE * PS_CAMERA_TILE - 1] == 0x8410);
    }
    ps_camera_fetch_destroy(cam);
    close(listener);
}

static void check_camera_decode(void) {
#if PS_TIER_ID >= 2
    static const uint8_t png[] = {137, 80, 78,  71,  13,  10,  26, 10, 0,  0,  0,   13,  73,  72,
                                  68,  82, 0,   0,   0,   1,   0,  0,  0,  1,  8,   6,   0,   0,
                                  0,   31, 21,  196, 137, 0,   0,  0,  13, 73, 68,  65,  84,  120,
                                  156, 99, 248, 207, 192, 240, 31, 0,  5,  0,  1,   255, 137, 153,
                                  61,  29, 0,   0,   0,   0,   73, 69, 78, 68, 174, 66,  96,  130};
    uint16_t pixels[PS_CAMERA_TILE * PS_CAMERA_TILE * 3 / 2];
    lv_image_dsc_t image;
    PS_CHECK(ps_camera_decode(png, sizeof(png), pixels, &image) == PS_OK);
    PS_CHECK(image.header.cf == LV_COLOR_FORMAT_RGB565A8 && image.data[1] == 248);
    PS_CHECK(ps_camera_decode(png, sizeof(png) - 1, pixels, &image) == PS_ERR_PROTOCOL);
#endif
}

void check_m19_camera(int32_t w, int32_t h) {
    static bool tested;
    if (!tested) {
        check_camera_loopback(false);
        check_camera_loopback(true);
        check_camera_decode();
        tested = true;
    }
    ps_ui_model model;
    lv_obj_t *layer;

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.caps.flags &= ~PS_CAP_CAMERA;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_camera_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(test_ui_find_label_text(layer, "No camera stream configured", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Camera", false) == NULL);
    lv_obj_clean(layer);

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.modules &= ~(1u << PS_MODULE_CAMERA);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_camera_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(test_ui_find_label_text(layer, "Camera disabled", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Camera", false) == NULL);
    lv_obj_clean(layer);

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_camera_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Camera", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Toolhead", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Overview", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "No live stream configured", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Timelapse: On", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Zoom 1x", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Rotate: Off", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Flip: Off", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Mirror: Off", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-camera", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    test_ui_click_label_button(layer, "Overview");
    test_ui_click_label_button(layer, "Toolhead");
    test_ui_click_label_button(layer, "Timelapse: On");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Timelapse: Off", false) != NULL);
    test_ui_click_label_button(layer, "Capture frame");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Enable timelapse first", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Frames captured: 0", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Captured frame", true) == NULL);

    test_ui_click_label_button(layer, "Timelapse: Off");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Timelapse: On", false) != NULL);
    test_ui_click_label_button(layer, "Capture frame");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Captured frame 1", true) != NULL);
    test_ui_click_label_button(layer, "Capture frame");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Captured frame 2", true) != NULL);
    test_ui_click_label_button(layer, "Reset frames");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Frames captured: 0", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Captured frame", true) == NULL);

    test_ui_click_label_button(layer, "Zoom 1x");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Zoom 2x", false) != NULL);
    test_ui_click_label_button(layer, "Zoom 2x");
    test_ui_click_label_button(layer, "Zoom 4x");
    test_ui_click_label_button(layer, "Zoom 8x");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Zoom 1x", false) != NULL);
    test_ui_click_label_button(layer, "Rotate: Off");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Rotate: On", false) != NULL);
    test_ui_click_label_button(layer, "Flip: Off");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Flip: On", false) != NULL);
    test_ui_click_label_button(layer, "Mirror: Off");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Mirror: On", false) != NULL);
    test_ui_click_label_button(layer, "Refresh");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "No live stream configured - refresh 1", false) !=
             NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Refresh requested", false) != NULL);

    test_ui_click_label_button(layer, "Close");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Camera", false) == NULL);
    lv_obj_clean(layer);

    ps_modal_camera_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Timelapse: On", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Zoom 1x", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Rotate: Off", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Frames captured: 0", false) != NULL);
    lv_obj_clean(layer);

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    layer = ps_ui_layer();
    lv_obj_t *cam_label = test_ui_find_label_text(ps_shell_content(), "Camera", false);
    PS_CHECK(cam_label != NULL);
    if (cam_label)
        lv_obj_send_event(lv_obj_get_parent(cam_label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Camera", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "No live stream configured", false) != NULL);
    lv_obj_clean(lv_layer_top());
}
