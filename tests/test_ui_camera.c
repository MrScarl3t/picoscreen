/*
 * Purpose: Headless smoke test rendering every view at all five breakpoints.
 * Ownership: Test owns the display and framebuffer; no files are written.
 * Threading: Single-threaded; LVGL initialised once.
 * Lifetime: Malloc per size, freed after each size.
 * Related: ui/ps_ui.h, sim/ps_mock.c, layout/ps_breakpoint.h
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

void check_m19_camera(int32_t w, int32_t h) {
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
