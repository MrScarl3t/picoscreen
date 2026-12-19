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

void check_stats_modal(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *close;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_stats(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Print statistics", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "3", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "67%", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "2h 00m", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "204.0 g", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "0h 40m", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-stats-modal", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    close = test_ui_find_label_text(layer, "Close", false);
    PS_CHECK(close != NULL);
    if (close)
        lv_obj_send_event(lv_obj_get_parent(close), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    model.history_count = 0;
    ps_ui_set_model(&model);
    lv_obj_clean(layer);
    ps_modal_stats(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "No print history yet", false) != NULL);
    lv_obj_clean(lv_layer_top());
}

void check_exclude_modal(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *label;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    model.object_count = 3;
    snprintf(model.objects[0], sizeof(model.objects[0]), "%s", "Benchy");
    snprintf(model.objects[1], sizeof(model.objects[1]), "%s", "Cube");
    snprintf(model.objects[2], sizeof(model.objects[2]), "%s", "Lid");
    model.excluded_count = 1;
    snprintf(model.excluded[0], sizeof(model.excluded[0]), "%s", "Cube");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_exclude(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Exclude Object (2D Build Plate Map)", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "2D BUILD PLATE MAP", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Excluded", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-exclude-modal", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    label = test_ui_find_label_text(layer, "Benchy", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Exclude object?", false) != NULL);
    label = test_ui_find_label_text(layer, "Cancel", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    label = test_ui_find_label_text(layer, "Close", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}

void check_alerts_modal(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *ack;
    ps_ui_event events[PS_UI_EVENTS_MAX];
    size_t count;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    ps_ui_events_record("M16 alert event", "Recorded fixture detail");
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_alerts(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "System Alerts & Notifications", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "RECENT EVENTS", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "M16 alert event", false) != NULL);
    ack = test_ui_find_label_text(layer, "Acknowledge", false);
    PS_CHECK(ack != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-alerts-modal", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    if (ack)
        lv_obj_send_event(lv_obj_get_parent(ack), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "System Alerts & Notifications", false) == NULL);
    count = ps_ui_events_snapshot(events, PS_UI_EVENTS_MAX);
    PS_CHECK(count > 0 && events[0].acknowledged);
    /* Acknowledge may leave an informational toast on layer_top. */
    lv_obj_clean(lv_layer_top());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
}
