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
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_spools_pick.h"
#include "ui/screens/ps_spools_remaining.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_wizard.h"
#include "ui/screens/ps_wizard_int.h"
#include "ui/widgets/ps_ui_widgets.h"

static void check_stats_fits(lv_obj_t *obj, const lv_area_t *bounds) {
    if (lv_obj_is_hidden(obj))
        return;
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    PS_CHECK(area.x1 >= bounds->x1 && area.y1 >= bounds->y1);
    PS_CHECK(area.x2 <= bounds->x2 && area.y2 <= bounds->y2);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i)
        check_stats_fits(lv_obj_get_child(obj, i), &area);
}

static void check_stats_theme(int32_t w, int32_t h, ps_ui_m3_mode_t theme) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *close;
    test_ui_fill_live(&model, true, true);
    model.active_screen = PS_SCREEN_ID_print;
    model.theme = theme;
    model.snap.filament_used_valid = true;
    model.snap.filament_used_mm = 12345.0f;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    test_ui_click_label_button(ps_shell_content(), PS_UI_TR(stats));
    lv_obj_update_layout(layer);
    lv_obj_t *title = test_ui_find_label_text(layer, "Print statistics", false);
    PS_CHECK(title != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Printing", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "68%", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "1h 12m", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "0h 34m", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "12.35 m", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "3", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "2", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "67%", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "2h 00m", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "204.0 g", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "0h 40m", false) != NULL);
    lv_obj_t *scrim = lv_obj_get_child(layer, 0);
    if (scrim && title) {
        lv_obj_t *dialog = lv_obj_get_parent(lv_obj_get_parent(title));
        lv_area_t bounds;
        lv_obj_get_coords(scrim, &bounds);
        lv_obj_t *body = ps_ui_m3_modal_body(dialog);
        PS_CHECK(lv_obj_get_scroll_bottom(body) == 0);
        PS_CHECK(!lv_obj_is_scrollable(body));
        check_stats_fits(dialog, &bounds);
    }
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm(theme == PS_UI_M3_MODE_LIGHT ? "m16-stats-modal-light" : "m16-stats-modal", w,
                     h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    model.snap.progress = 0.81f;
    model.snap.print_duration_s += 60u;
    model.eta_s = 0;
    model.snap.filament_used_valid = false;
    ps_ui_set_model(&model);
    PS_CHECK(test_ui_find_label_text(layer, "81%", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "1h 13m", false) != NULL);
    PS_CHECK(test_ui_count_label_text(layer, "Unknown", false) == 2);

    model.snap.state = PS_PRINT_PAUSED;
    ps_ui_set_model(&model);
    PS_CHECK(test_ui_find_label_text(layer, "Paused", false) != NULL);
    model.snap.state = PS_PRINT_COMPLETE;
    ps_ui_set_model(&model);
    PS_CHECK(test_ui_find_label_text(layer, "Print complete", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "100%", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "0h 00m", false) != NULL);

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
    lv_obj_clean(layer);
    model.caps.flags &= ~PS_CAP_HISTORY;
    model.link_stale = true;
    ps_ui_set_model(&model);
    ps_modal_stats(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Print history is not available on this printer",
                                     false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Printer offline", false) != NULL);
    lv_obj_clean(lv_layer_top());
}

void check_stats_modal(int32_t w, int32_t h) {
    check_stats_theme(w, h, PS_UI_M3_MODE_DARK);
    check_stats_theme(w, h, PS_UI_M3_MODE_LIGHT);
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
    model.alert_count = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    ps_ui_events_record("M16 alert event", "Recorded fixture detail\n"
                                           "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n"
                                           "11\n12\n13\n14\n15\n16\n17\n18\n19\n20");
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_alerts(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    const char *heading = "System Alerts & Notifications";
    lv_obj_t *title = test_ui_find_label_text(layer, heading, false);
    PS_CHECK(title != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "RECENT EVENTS", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "M16 alert event", false) != NULL);
    ack = test_ui_find_label_text(layer, "Acknowledge", false);
    PS_CHECK(ack != NULL);
    lv_obj_t *badge_label = test_ui_find_label_text(layer, "0", false);
    lv_obj_t *badge = badge_label ? lv_obj_get_parent(badge_label) : NULL;
    PS_CHECK(badge && lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                                  ps_ui_m3_role_color(PS_UI_M3_ROLE_SURFACE_CONTAINER)));
    lv_obj_t *dialog = title ? lv_obj_get_parent(lv_obj_get_parent(title)) : NULL;
    if (dialog && ack) {
        lv_obj_t *body = ps_ui_m3_modal_body(dialog);
        lv_obj_t *footer = ps_ui_m3_modal_footer(dialog);
        lv_area_t body_area, footer_area, dialog_area, content_area;
        lv_obj_get_coords(body, &body_area);
        lv_obj_get_coords(footer, &footer_area);
        lv_obj_get_coords(dialog, &dialog_area);
        lv_obj_get_coords(ps_shell_content(), &content_area);
        PS_CHECK(dialog_area.x1 >= content_area.x1 + ps_ui_m3_scale_px(16));
        PS_CHECK(body_area.y2 < footer_area.y1 && footer_area.y2 <= dialog_area.y2);
        PS_CHECK(lv_obj_get_style_bg_opa(footer, LV_PART_MAIN) == LV_OPA_COVER);
        PS_CHECK(lv_obj_get_style_border_side(footer, LV_PART_MAIN) == LV_BORDER_SIDE_TOP);
        PS_CHECK(lv_obj_has_state(lv_obj_get_parent(ack), LV_STATE_DISABLED));
        PS_CHECK(lv_obj_get_scroll_bottom(body) > 0);
        lv_obj_scroll_to_y(body, lv_obj_get_scroll_bottom(body), LV_ANIM_OFF);
        lv_area_t scrolled_footer;
        lv_obj_get_coords(footer, &scrolled_footer);
        PS_CHECK(scrolled_footer.y1 == footer_area.y1 && scrolled_footer.y2 == footer_area.y2);
        PS_CHECK(lv_obj_get_scroll_bottom(body) == 0);
        lv_obj_scroll_to_y(body, 0, LV_ANIM_OFF);
    }
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-alerts-modal", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    if (ack)
        lv_obj_send_event(lv_obj_get_parent(ack), LV_EVENT_CLICKED, NULL);
    PS_CHECK(test_ui_find_label_text(layer, heading, false) != NULL);
    PS_CHECK(ps_ui_events_has_unread());
    ps_ui_m3_modal_close(dialog);

    model.alert_count = 1;
    snprintf(model.alerts[0], sizeof(model.alerts[0]), "%s", "M16 active alert");
    ps_ui_set_model(&model);
    ps_modal_alerts(layer, ps_ui_ctx_get());
    ack = test_ui_find_label_text(layer, "Acknowledge", false);
    PS_CHECK(ack && !lv_obj_has_state(lv_obj_get_parent(ack), LV_STATE_DISABLED));
    if (ack)
        lv_obj_send_event(lv_obj_get_parent(ack), LV_EVENT_CLICKED, NULL);
    PS_CHECK(test_ui_find_label_text(layer, heading, false) == NULL);
    count = ps_ui_events_snapshot(events, PS_UI_EVENTS_MAX);
    PS_CHECK(count > 0 && events[0].acknowledged);
    PS_CHECK(!ps_ui_events_has_unread());
    /* Acknowledge may leave an informational toast on layer_top. */
    lv_obj_clean(lv_layer_top());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
}
