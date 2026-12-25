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
#include "ps_mock.h"
#include "ps_test_util.h"
#include "ps_ui_test_harness.h"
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
#include "ui/widgets/ps_ui_widgets.h"

void mock_usb_files(ps_ui_model *model) {
    static const char *const names[] = {"USB_Benchy.gcode", "USB_Cube.gcode"};
    static const char *const paths[] = {"usb/USB_Benchy.gcode", "usb/USB_Cube.gcode"};
    model->usb_present = true;
    snprintf(model->usb_mount, sizeof(model->usb_mount), "%s", "/media/usb0");
    model->usb_file_count = 2;
    for (uint8_t i = 0; i < model->usb_file_count; i++) {
        snprintf(model->usb_files[i].name, sizeof(model->usb_files[i].name), "%s", names[i]);
        snprintf(model->usb_files[i].path, sizeof(model->usb_files[i].path), "%s", paths[i]);
        snprintf(model->usb_files[i].filament_type, sizeof(model->usb_files[i].filament_type), "%s",
                 "PLA");
        model->usb_files[i].size = 480000u + (uint64_t)i * 1000u;
        model->usb_files[i].modified = 1700000000 + (int64_t)i * 100;
        model->usb_files[i].minutes = 22u + (uint32_t)i;
        model->usb_files[i].grams = 42.0f + (float)i;
    }
}

static void check_quick_action_geometry(lv_obj_t *content, lv_obj_t *banner_box,
                                        lv_obj_t *quick_card, const char *text) {
    lv_obj_t *label = test_ui_find_label_text(content, text, false);
    PS_CHECK(label != NULL);
    if (!label)
        return;
    lv_obj_t *button = lv_obj_get_parent(label);
    lv_area_t label_area;
    lv_area_t button_area;
    lv_area_t card_area;
    lv_area_t banner_area;
    lv_area_t content_area;
    lv_obj_get_coords(label, &label_area);
    lv_obj_get_coords(button, &button_area);
    lv_obj_get_coords(quick_card, &card_area);
    lv_obj_get_coords(banner_box, &banner_area);
    lv_obj_get_coords(content, &content_area);
    PS_CHECK(!lv_obj_is_hidden(label) && !lv_obj_is_hidden(button));
    PS_CHECK(lv_obj_get_width(label) > 0 && lv_obj_get_height(label) > 0);
    PS_CHECK(lv_obj_get_width(button) > 0 && lv_obj_get_height(button) > 0);
    PS_CHECK(button_area.x1 >= card_area.x1 && button_area.x2 <= card_area.x2);
    PS_CHECK(button_area.y1 >= card_area.y1 && button_area.y2 <= card_area.y2);
    PS_CHECK(label_area.x1 >= button_area.x1 && label_area.x2 <= button_area.x2);
    PS_CHECK(label_area.y1 >= button_area.y1 && label_area.y2 <= button_area.y2);
    PS_CHECK(label_area.x1 >= card_area.x1 && label_area.x2 <= card_area.x2);
    PS_CHECK(label_area.y1 >= card_area.y1 && label_area.y2 <= card_area.y2);
    PS_CHECK(button_area.y1 >= banner_area.y2);
    PS_CHECK(label_area.y1 >= banner_area.y2);
    PS_CHECK(button_area.x1 >= content_area.x1 && button_area.x2 <= content_area.x2);
    PS_CHECK(label_area.x1 >= content_area.x1 && label_area.x2 <= content_area.x2);
}

static void open_usb_modal(ps_ui_model *model, const char *path, const char *display) {
    lv_obj_clean(lv_layer_top());
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_ui_build(lv_screen_active(), model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    ps_modal_usb_file(ps_ui_layer(), path, display);
    lv_obj_update_layout(ps_ui_layer());
}

static void check_io19_usb_targets(void) {
    ps_ui_model model;
    file_intent_capture cap;
    lv_obj_t *layer;
    test_ui_fill_live(&model, false, true);
    model.control_enabled = true;
    model.active_screen = PS_SCREEN_ID_print;
    mock_usb_files(&model);
    model.usb_file_count = 3;
    snprintf(model.usb_files[0].name, sizeof(model.usb_files[0].name), "%s", "nested.gcode");
    snprintf(model.usb_files[0].path, sizeof(model.usb_files[0].path), "%s",
             "usb/folder/nested.gcode");
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_file_intent, &cap);

    open_usb_modal(&model, "usb/folder/nested.gcode", NULL);
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "nested.gcode", false) != NULL);
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) != NULL);
    test_ui_click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "usb/folder/nested.gcode") == 0);
    lv_obj_clean(ps_ui_layer());

    open_usb_modal(&model, "USB_Cube.gcode", NULL);
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "USB_Cube.gcode", false) != NULL);
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) != NULL);
    test_ui_click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "usb/USB_Cube.gcode") == 0);
    lv_obj_clean(ps_ui_layer());

    open_usb_modal(&model, "USB_Cube.gcode", NULL);
    layer = ps_ui_layer();
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Copy to Internal");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_FILE_COPY);
    PS_CHECK(strcmp(cap.text, "usb/USB_Cube.gcode") == 0);
    PS_CHECK(strcmp(cap.dest, "gcodes/USB_Cube.gcode") == 0);
    lv_obj_clean(ps_ui_layer());
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

static void check_usb_modal_oversized_count(void) {
    ps_ui_model model;
    file_intent_capture cap;
    lv_obj_t *layer;
    test_ui_fill_live(&model, false, true);
    model.control_enabled = true;
    model.active_screen = PS_SCREEN_ID_print;
    model.usb_present = true;
    snprintf(model.usb_mount, sizeof(model.usb_mount), "%s", "/media/usb0");
    memset(model.usb_files, 0, sizeof(model.usb_files));
    model.usb_file_count = 255;
    snprintf(model.usb_files[PS_UI_USB_FILES_MAX - 1].name,
             sizeof(model.usb_files[PS_UI_USB_FILES_MAX - 1].name), "%s", "found-at-15.gcode");
    snprintf(model.usb_files[PS_UI_USB_FILES_MAX - 1].path,
             sizeof(model.usb_files[PS_UI_USB_FILES_MAX - 1].path), "%s", "usb/oversized.gcode");
    snprintf(model.usb_files[PS_UI_USB_FILES_MAX - 1].filament_type,
             sizeof(model.usb_files[PS_UI_USB_FILES_MAX - 1].filament_type), "%s", "PLA");
    model.usb_files[PS_UI_USB_FILES_MAX - 1].minutes = 12;
    model.usb_files[PS_UI_USB_FILES_MAX - 1].grams = 8.0f;
    model.usb_files[PS_UI_USB_FILES_MAX - 1].size = 4096;
    model.usb_files[PS_UI_USB_FILES_MAX - 1].modified = 1700000000;
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_file_intent, &cap);

    open_usb_modal(&model, "usb/oversized.gcode", NULL);
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "found-at-15.gcode", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "usb/oversized.gcode", false) == NULL);
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) != NULL);
    test_ui_click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "usb/oversized.gcode") == 0);
    lv_obj_clean(ps_ui_layer());
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    lv_obj_clean(lv_layer_top());
}

void check_m19_usb(int32_t w, int32_t h) {
    static const char *const banner_text = "USB drive connected - tap to view files";
    ps_ui_model model;
    ps_ui_model empty;
    ps_ui_model off;
    lv_obj_t *layer;

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    mock_usb_files(&model);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_usb_banner_reset();
    lv_obj_clean(lv_layer_top());
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "USB", false) != NULL);

    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_USB);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "USB drive", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "/media/usb0", false) == NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "USB_Benchy.gcode", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "USB_Cube.gcode", false) != NULL);
    PS_CHECK(test_ui_count_label_text(ps_shell_content(), "Print", false) == 0);
    PS_CHECK(test_ui_count_label_text(ps_shell_content(), "Copy to Internal", false) == 0);
    PS_CHECK(count_buttons(tile_card_for_label(ps_shell_content(), "USB_Benchy.gcode")) == 0);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-usb", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    empty = model;
    empty.usb_file_count = 0;
    ps_ui_set_model(&empty);
    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "No files on USB drive", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-usb-empty", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    off = model;
    off.usb_present = false;
    ps_ui_set_model(&off);
    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_FILES);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "USB", false) == NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Files", false) != NULL);

    lv_obj_clean(lv_layer_top());
    ps_usb_banner_reset();
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), banner_text, false) == NULL);
    ps_ui_set_model(&model);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(layer, banner_text, false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, banner_text, false) != NULL);
    lv_obj_t *banner = test_ui_find_label_text(content, banner_text, false);
    if (banner)
        lv_obj_send_event(lv_obj_get_parent(banner), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(10);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_USB);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "USB drive", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), banner_text, false) == NULL);

    ps_usb_banner_reset();
    ps_ui_set_model(&off);
    ps_ui_set_model(&model);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    banner = test_ui_find_label_text(content, banner_text, false);
    PS_CHECK(banner != NULL);
    ps_ui_rebuild();
    content = ps_shell_content();
    lv_obj_clean(layer);
    lv_obj_update_layout(content);
    PS_CHECK(test_ui_find_label_text(content, banner_text, false) != NULL);
    test_ui_advance_ms(5100);
    PS_CHECK(test_ui_find_label_text(content, banner_text, false) == NULL);

    ps_ui_set_model(&off);
    ps_ui_set_model(&model);
    content = ps_shell_content();
    banner = test_ui_find_label_text(content, banner_text, false);
    PS_CHECK(banner != NULL);
    lv_obj_t *slot = ps_shell_usb_slot();
    if (banner)
        lv_obj_delete(lv_obj_get_parent(banner));
    test_ui_advance_ms(5100);
    PS_CHECK(slot != NULL && ps_shell_usb_slot() == slot);

    ps_usb_banner_reset();
    ps_print_show_tab(PS_PRINT_TAB_FILES);
    lv_obj_clean(lv_layer_top());
    test_ui_fill_live(&model, false, true);
    model.caps.flags |= PS_CAP_CAMERA;
    model.modules |= (1u << PS_MODULE_CAMERA);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    mock_usb_files(&model);
    ps_ui_set_model(&model);
    content = ps_shell_content();
    lv_obj_update_layout(content);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-usb-home", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    lv_obj_t *home_banner = test_ui_find_label_text(content, banner_text, false);
    lv_obj_t *move = test_ui_find_label_text(content, "Move / Home", false);
    lv_obj_t *preheat = test_ui_find_label_text(content, "Preheat", false);
    lv_obj_t *camera = test_ui_find_label_text(content, "Camera", false);
    PS_CHECK(home_banner != NULL);
    PS_CHECK(move != NULL);
    PS_CHECK(preheat != NULL);
    PS_CHECK(camera != NULL);
    PS_CHECK(test_ui_find_label_text(ps_ui_layer(), banner_text, false) == NULL);
    if (home_banner && move && preheat && camera) {
        lv_obj_t *banner_box = lv_obj_get_parent(home_banner);
        lv_obj_t *quick_card =
            lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(move))));
        lv_area_t banner_area;
        lv_area_t card_area;
        lv_obj_get_coords(banner_box, &banner_area);
        lv_obj_get_coords(quick_card, &card_area);
        PS_CHECK(banner_area.y2 <= card_area.y1);
        PS_CHECK(banner_area.x2 < card_area.x1 || card_area.x2 < banner_area.x1 ||
                 banner_area.y2 < card_area.y1 || card_area.y2 < banner_area.y1);
        PS_CHECK(lv_obj_get_width(home_banner) > 0 && lv_obj_get_height(home_banner) > 0);
        check_quick_action_geometry(content, banner_box, quick_card, "Move / Home");
        check_quick_action_geometry(content, banner_box, quick_card, "Preheat");
        check_quick_action_geometry(content, banner_box, quick_card, "Camera");
    }
    lv_obj_clean(ps_ui_layer());
    lv_obj_update_layout(content);
    PS_CHECK(test_ui_find_label_text(content, banner_text, false) != NULL);
    test_ui_advance_ms(5100);
    PS_CHECK(test_ui_find_label_text(content, banner_text, false) == NULL);

    ps_usb_banner_reset();
    lv_obj_clean(lv_layer_top());
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);

    check_io19_usb_targets();
    check_usb_modal_oversized_count();
}

#if PS_TIER_ID >= 3

#endif
