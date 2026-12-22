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

#include "config/ps_policy.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"

#include "ps_mock.h"
#include "ps_test_util.h"
#include "test_ui_internal.h"
#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/ps_usb_banner.h"
#include "ui/screens/ps_calibration.h"
#include "ui/screens/ps_camera_fetch.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_guide_tour.h"
#include "ui/screens/ps_home_graph.h"
#include "ui/screens/ps_modal_camera.h"
#include "ui/screens/ps_modal_color.h"
#include "ui/screens/ps_modal_dryer.h"
#include "ui/screens/ps_modal_exclude.h"
#include "ui/screens/ps_modal_file.h"
#include "ui/screens/ps_modal_mmu_path.h"
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modal_temp_internal.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_badge.h"
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_spools_pick.h"
#include "ui/screens/ps_spools_remaining.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_wizard.h"
#include "ui/screens/ps_wizard_int.h"

static void check_camera_loopback(void) {
    static bool tested;
    if (tested)
        return;
    tested = true;
    static const char *list =
        "{\"result\":{\"webcams\":[{\"enabled\":false,\"snapshot_url\":\"/skip\"},"
        "{\"enabled\":true,\"snapshot_url\":\"/snapshot\"}]}}";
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
    ps_url printer = {.host = "127.0.0.1", .port = ntohs(address.sin_port)};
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
            const void *body = served ? (const void *)jpeg : (const void *)list;
            size_t length = served ? sizeof(jpeg) : strlen(list);
            char header[100];
            int header_length = snprintf(header, sizeof(header),
                                         "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n", length);
            PS_CHECK(send(peer, header, (size_t)header_length, MSG_NOSIGNAL) == header_length);
            PS_CHECK(send(peer, body, length, MSG_NOSIGNAL) == (ssize_t)length);
            served++;
        }
        close(peer);
    }
    PS_CHECK(served == 2 && done && ps_camera_fetch_image(cam) != NULL);
    ps_camera_fetch_destroy(cam);
    close(listener);
}

void check_m19_camera(int32_t w, int32_t h) {
    check_camera_loopback();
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
