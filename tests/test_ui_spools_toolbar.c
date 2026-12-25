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
#include "ui/screens/ps_spools_filter.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_spools_pick.h"
#include "ui/screens/ps_spools_remaining.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_wizard.h"
#include "ui/screens/ps_wizard_int.h"
#include "ui/widgets/ps_ui_widgets.h"

#if PS_TIER_ID >= 3
static void capture_spools_frame(const char *tag, int32_t w, int32_t h) {
    lv_obj_update_layout(lv_screen_active());
    lv_refr_now(NULL);
    test_ui_dump_ppm(tag, w, h);
}
void capture_spools(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.caps.flags |= PS_CAP_MMU | PS_CAP_AFC;
    model.toolheads = 2;
    model.spools.lane_count = 2;
    ps_spools_host_reset();
    ps_spools_filter_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 0);
    ps_ui_refresh_screen();
    capture_spools_frame("spools-all", w, h);
    ps_spools_filter_select(0);
    ps_ui_refresh_screen();
    capture_spools_frame("spools-filtered-t0", w, h);
    ps_spools_filter_select(1);
    ps_ui_refresh_screen();
    capture_spools_frame("spools-filtered-t1", w, h);
    ps_spools_filter_reset();
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 1);
    ps_ui_refresh_screen();
    capture_spools_frame("spools-spoolman", w, h);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 0);
    ps_ui_refresh_screen();
    ps_spool_editor_open(ps_ui_layer(), ps_ui_ctx_get());
    capture_spools_frame("m16-spool-editor", w, h);
    lv_obj_clean(ps_ui_layer());
}

void check_task9_spool_layout(int32_t w, int32_t h) {
    check_task10_sorter(w, h);
    check_task11_spool_activity(w, h);
    static const uint8_t counts[] = {1, 2, 5};
    static const char *const tags[] = {"task9-one", "task9-two", "task9-many"};
    for (size_t n = 0; n < sizeof(counts) / sizeof(counts[0]); n++) {
        ps_ui_model model;
        test_ui_fill_live(&model, false, true);
        model.active_screen = PS_SCREEN_ID_spools;
        model.file_layout = PS_PRINT_LAYOUT_AUTO;
        model.toolheads = 1;
        memset(&model.spools, 0, sizeof(model.spools));
        model.spools.lane_count = counts[n];
        for (uint8_t i = 0; i < counts[n]; i++) {
            model.spools.lanes[i].index = i;
            model.spools.lanes[i].present = true;
        }
        ps_spools_host_reset();
        ps_spools_filter_reset();
        lv_obj_clean(lv_layer_top());
        ps_ui_build(lv_screen_active(), &model);
        ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 0);
        ps_ui_show_screen(PS_SCREEN_ID_spools);
        lv_obj_update_layout(lv_screen_active());
        lv_obj_t *title = test_ui_find_label_text(ps_shell_content(), "S1 - T0", false);
        PS_CHECK(title != NULL);
        if (!title)
            continue;
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(title));
        lv_obj_t *row = lv_obj_get_parent(card);
        lv_obj_t *grid = lv_obj_get_parent(row);
        PS_CHECK(lv_obj_get_child_count(grid) == (counts[n] + 3u) / 4u);
        PS_CHECK(lv_obj_get_child_count(row) == (counts[n] < 4 ? counts[n] : 4));
        PS_CHECK(lv_obj_get_width(card) > 0 && lv_obj_get_height(card) > 0);
        if (counts[n] == 1) {
            PS_CHECK(lv_obj_get_width(card) == lv_obj_get_content_width(row));
            PS_CHECK(lv_obj_get_height(card) == lv_obj_get_content_height(grid));
        } else {
            PS_CHECK(lv_obj_get_width(card) < lv_obj_get_content_width(row));
        }
        capture_spools_frame(tags[n], w, h);
    }
    ps_spools_filter_reset();
    ps_spools_host_reset();
    lv_obj_clean(lv_layer_top());
}

void check_task6_group_padding(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.toolheads = 1;
    model.spools.lane_count = 0;
    model.spools.enabled = true;
    model.spools.available = true;
    model.spools.spool_count = 1;
    model.spools.spools[0].id = 1;
    model.spools.active_id = 1;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    ps_spools_host_reset();
    ps_spools_host_sync(&model.spools, model.toolheads, true);
    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spool_editor_open_slot(layer, ps_ui_ctx_get(), 0);
    lv_obj_update_layout(layer);
    lv_obj_t *caption = test_ui_find_label_text(layer, "INFINITE GROUP", false);
    lv_obj_t *adjacent = test_ui_find_label_text(layer, "REMAINING", false);
    PS_CHECK(caption && adjacent);
    if (!caption || !adjacent)
        return;
    lv_obj_t *row = lv_obj_get_parent(caption);
    lv_obj_t *button = lv_obj_get_child(row, 1);
    PS_CHECK(button != NULL);
    if (!button)
        return;
    lv_area_t row_bounds, caption_bounds, adjacent_bounds, off_bounds, on_bounds;
    lv_obj_get_coords(row, &row_bounds);
    lv_obj_get_coords(caption, &caption_bounds);
    lv_obj_get_coords(adjacent, &adjacent_bounds);
    lv_obj_get_coords(button, &off_bounds);
    PS_CHECK(caption_bounds.x1 - adjacent_bounds.x1 == ps_ui_m3_space(2));
    PS_CHECK(caption_bounds.x1 - row_bounds.x1 == ps_ui_m3_space(2));
    PS_CHECK(row_bounds.x2 - off_bounds.x2 == ps_ui_m3_space(2));
    PS_CHECK(off_bounds.x1 > caption_bounds.x2);
    PS_CHECK(off_bounds.x1 >= 0 && off_bounds.x2 < w);
    PS_CHECK(lv_display_get_horizontal_resolution(lv_display_get_default()) == w);
    PS_CHECK(lv_display_get_vertical_resolution(lv_display_get_default()) == h);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    PS_CHECK(strcmp(lv_label_get_text(label), "Off") == 0);
    lv_area_t label_bounds;
    lv_obj_get_coords(label, &label_bounds);
    PS_CHECK(abs(label_bounds.x1 + label_bounds.x2 - off_bounds.x1 - off_bounds.x2) <= 2);
    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(strcmp(lv_label_get_text(label), "Group A") == 0);
    lv_obj_get_coords(button, &on_bounds);
    PS_CHECK(row_bounds.x2 - on_bounds.x2 == ps_ui_m3_space(2));
    PS_CHECK(on_bounds.x1 > caption_bounds.x2 && on_bounds.x2 < w);
    lv_obj_get_coords(label, &label_bounds);
    PS_CHECK(abs(label_bounds.x1 + label_bounds.x2 - on_bounds.x1 - on_bounds.x2) <= 2);
    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(strcmp(lv_label_get_text(label), "Off") == 0);
    lv_obj_get_coords(button, &on_bounds);
    PS_CHECK(on_bounds.x1 == off_bounds.x1 && on_bounds.x2 == off_bounds.x2);
    lv_obj_clean(layer);
    lv_obj_clean(lv_layer_top());
    ps_spools_host_reset();
}

static void check_spools_toolbar_label_inside(lv_obj_t *content, const char *text) {
    lv_obj_t *label = test_ui_find_label_text(content, text, false);
    PS_CHECK(label != NULL);
    if (!label)
        return;
    lv_obj_t *widget = lv_obj_get_parent(label);
    lv_area_t widget_area;
    lv_area_t label_area;
    lv_area_t content_area;
    lv_obj_get_coords(widget, &widget_area);
    lv_obj_get_coords(label, &label_area);
    lv_obj_get_coords(content, &content_area);
    PS_CHECK(widget_area.x1 >= content_area.x1);
    PS_CHECK(widget_area.x2 <= content_area.x2);
    PS_CHECK(widget_area.y1 >= content_area.y1);
    PS_CHECK(widget_area.y2 <= content_area.y2);
    PS_CHECK(label_area.x2 <= content_area.x2);
    PS_CHECK(lv_obj_get_width(label) > 0 && lv_obj_get_height(label) > 0);
}

void check_m19_spools_toolbar(int32_t w, int32_t h) {
    ps_ui_model toolbar;
    ps_ui_model saved = *ps_ui_model_get();
    gcode_capture cap;
    lv_obj_t *layer;
    static const char *const toolbar_labels[] = {
        "Toolheads", "Spoolman", "All (2)", "T0", "T1", "Dryer", "MMU",
    };
    static const char *const drying_labels[] = {"Drying 55°C", "MMU", "T0"};

    test_ui_fill_live(&toolbar, false, true);
    toolbar.active_screen = PS_SCREEN_ID_spools;
    toolbar.caps.flags |= PS_CAP_DRYER | PS_CAP_MMU | PS_CAP_AFC;
    toolbar.toolheads = 2;
    memset(&toolbar.spools, 0, sizeof(toolbar.spools));
    toolbar.spools.enabled = true;
    toolbar.spools.available = true;
    toolbar.spools.active_id = 1;
    toolbar.spools.lane_count = 2;
    for (uint8_t i = 0; i < toolbar.spools.lane_count; i++) {
        ps_tool_lane *lane = &toolbar.spools.lanes[i];
        lane->index = i;
        lane->spool_id = (int32_t)i + 1;
        snprintf(lane->material, sizeof(lane->material), "%s", i == 0 ? "PLA" : "PETG");
        lane->color_rgb = i == 0 ? 0x2563EBu : 0xF59E0Bu;
        lane->remaining_pct = 75.0f;
        lane->present = true;
    }
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &toolbar);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-spools-toolbar", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    for (size_t i = 0; i < sizeof(toolbar_labels) / sizeof(toolbar_labels[0]); i++)
        check_spools_toolbar_label_inside(ps_shell_content(), toolbar_labels[i]);

    ps_ui_intent_set_control(true);
    memset(&cap, 0, sizeof(cap));
    ps_ui_intent_set_sink(sink_capture_gcode, &cap);
    test_ui_click_label_button(ps_shell_content(), "Dryer");
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    test_ui_click_label_button(layer, "PETG/TPU 55°C 6h");
    test_ui_click_label_button(layer, "Start");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_GCODE);
    ps_modal_dryer_command_completed(cap.completion_tag, PS_OK);
    test_ui_advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    for (size_t i = 0; i < sizeof(drying_labels) / sizeof(drying_labels[0]); i++)
        check_spools_toolbar_label_inside(ps_shell_content(), drying_labels[i]);

    test_ui_click_label_button(ps_shell_content(), "Drying 55°C");
    lv_obj_update_layout(layer);
    test_ui_click_label_button(layer, "Stop dryer");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 2 && cap.kind == PS_INTENT_GCODE);
    ps_modal_dryer_command_completed(cap.completion_tag, PS_OK);
    test_ui_advance_ms(20);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());

    ps_ui_build(lv_screen_active(), &saved);
    ps_ui_show_screen(saved.active_screen);
}
#endif
