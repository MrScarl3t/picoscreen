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

static void count_dark_tick(lv_timer_t *timer) {
    unsigned *count = lv_timer_get_user_data(timer);
    (*count)++;
}

static void check_dark_timers(void) {
    unsigned count = 0;
    lv_timer_t *existing = ps_ui_timer_create(count_dark_tick, 20, &count);
    PS_CHECK(existing != NULL);
    ps_ui_set_display_dark(true);
    lv_timer_t *created_dark = ps_ui_timer_create(count_dark_tick, 20, &count);
    PS_CHECK(created_dark != NULL);
    test_ui_advance_ms(80);
    PS_CHECK(count == 0);
    ps_ui_timer_delete(existing);
    ps_ui_set_display_dark(false);
    test_ui_advance_ms(80);
    PS_CHECK(count > 0);
    ps_ui_timer_delete(created_dark);
    unsigned stopped = count;
    test_ui_advance_ms(80);
    PS_CHECK(count == stopped);
}

void check_lock_overlay(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    model.touch_lock_hold_ms = 2000;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);

    PS_CHECK(ps_ui_intent_submit(ps_intent_screen_lock(true)) == PS_OK);
    PS_CHECK(ps_overlays_locked());
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "TOUCHSCREEN LOCKED", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m15-lock", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    lv_obj_t *lock_label = test_ui_find_label_text(layer, "LOCK", false);
    PS_CHECK(lock_label != NULL);
    if (!lock_label) {
        lv_obj_clean(lv_layer_top());
        return;
    }
    lv_obj_t *button = lv_obj_get_parent(lock_label);
    check_dark_timers();
    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    test_ui_advance_ms(500);
    ps_ui_set_display_dark(true);
    test_ui_advance_ms(2500);
    ps_ui_set_display_dark(false);
    test_ui_advance_ms(100);
    PS_CHECK(ps_overlays_locked());
    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    test_ui_advance_ms(900);
    lv_obj_send_event(button, LV_EVENT_RELEASED, NULL);
    test_ui_advance_ms(1600);
    PS_CHECK(ps_overlays_locked());

    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    test_ui_advance_ms(2050);
    PS_CHECK(!ps_overlays_locked());
    PS_CHECK(test_ui_find_label_text(layer, "TOUCHSCREEN LOCKED", false) == NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Touchscreen Unlocked", false) != NULL);
    test_ui_advance_ms(3200);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}

void check_aod_overlay(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, true, true);
    model.active_screen = 0;
    model.snap.progress = 0.68f;
    model.eta_s = 2040;
    model.ambient_pixel_shift = true;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    ps_overlays_set_ambient(PS_AMBIENT_OVERLAY_AOD);
    PS_CHECK(ps_overlays_ambient_aod());
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "Estimated time left", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "68% complete", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Tool 205°C • Bed 60°C", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "34m", false) != NULL);
    lv_obj_update_layout(layer);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m15-aod", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    test_ui_advance_ms(1100);
    PS_CHECK(ps_overlays_ambient_aod());
    lv_obj_t *root = lv_obj_get_child(layer, 0);
    lv_obj_t *content = root ? lv_obj_get_child(root, 0) : NULL;
    PS_CHECK(content != NULL);
    if (content) {
        lv_tick_inc(60000);
        lv_timer_handler();
        PS_CHECK(lv_obj_get_style_translate_x(content, 0) != 0 ||
                 lv_obj_get_style_translate_y(content, 0) != 0);
        model.ambient_pixel_shift = false;
        ps_ui_set_model(&model);
        PS_CHECK(lv_obj_get_style_translate_x(content, 0) == 0);
        PS_CHECK(lv_obj_get_style_translate_y(content, 0) == 0);
        model.ambient_pixel_shift = true;
        ps_ui_set_model(&model);
    }
    ps_overlays_set_ambient(PS_AMBIENT_OVERLAY_NONE);
    PS_CHECK(!ps_overlays_ambient_aod());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}

void check_fault_overlay(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    lv_obj_t *layer = ps_ui_layer();

    ps_overlays_raise_fault("Emergency stop — restart required");
    PS_CHECK(ps_overlays_fault_active());
    PS_CHECK(test_ui_find_label_text(layer, "Emergency stop - restart required", true) != NULL);
    lv_obj_t *lbl = test_ui_find_label_text(layer, "Emergency stop", true);
    PS_CHECK(lbl != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m15-fault", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    if (lbl)
        lv_obj_send_event(lv_obj_get_parent(lbl), LV_EVENT_CLICKED, NULL);
    PS_CHECK(!ps_overlays_fault_active());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());

    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    model.klippy_shutdown = true;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    PS_CHECK(ps_overlays_fault_active());
    lbl = test_ui_find_label_text(layer, "Firmware shutdown", true);
    PS_CHECK(lbl != NULL);
    if (lbl)
        lv_obj_send_event(lv_obj_get_parent(lbl), LV_EVENT_CLICKED, NULL);
    PS_CHECK(!ps_overlays_fault_active());
    ps_ui_set_model(&model);
    PS_CHECK(!ps_overlays_fault_active());
    model.klippy_shutdown = false;
    ps_ui_set_model(&model);
    model.klippy_shutdown = true;
    ps_ui_set_model(&model);
    PS_CHECK(ps_overlays_fault_active());
    if (ps_overlays_fault_active()) {
        lbl = test_ui_find_label_text(layer, "Firmware shutdown", true);
        if (lbl)
            lv_obj_send_event(lv_obj_get_parent(lbl), LV_EVENT_CLICKED, NULL);
    }
    PS_CHECK(!ps_overlays_fault_active());
    lv_obj_clean(lv_layer_top());

    test_ui_fill_live(&model, true, true);
    model.active_screen = 0;
    model.snap.state = PS_PRINT_ERROR;
    model.alert_count = 0;
    snprintf(model.snap.message, sizeof(model.snap.message), "Filament runout detected");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    PS_CHECK(ps_overlays_fault_active());
    PS_CHECK(test_ui_find_label_text(layer, "Filament runout", true) != NULL);
    model.fault_attention = 2;
    ps_ui_set_model(&model);
    test_ui_advance_ms(1000);
    if (ps_overlays_fault_active()) {
        lbl = test_ui_find_label_text(layer, "Filament runout", true);
        if (lbl)
            lv_obj_send_event(lv_obj_get_parent(lbl), LV_EVENT_CLICKED, NULL);
    }
    PS_CHECK(!ps_overlays_fault_active());
    lv_obj_clean(lv_layer_top());
}
