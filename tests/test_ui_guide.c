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

void check_m21_guide_tour(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    static const char *const titles[] = {"Quick Controls & Graph", "Smart Navigation",
                                         "Power Shortcuts", "Safety & Sleep"};

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    if (ps_wizard_active())
        ps_wizard_close();
    if (ps_guide_tour_active())
        ps_guide_tour_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);

    PS_CHECK(!ps_guide_tour_active());
    PS_CHECK(ps_guide_tour_open(layer));
    PS_CHECK(ps_guide_tour_active());
    PS_CHECK(ps_guide_tour_slide() == 0);
    for (int32_t i = 0; i < 4; i++) {
        char progress[16];
        char tag[48];
        ps_guide_tour_show_slide(i);
        PS_CHECK(ps_guide_tour_slide() == i);
        lv_obj_update_layout(layer);
        snprintf(progress, sizeof(progress), "%d/4", (int)i + 1);
        PS_CHECK(test_ui_find_label_text(layer, "Tips & Tricks", false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, progress, false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, titles[i], false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, "rotary dial", true) == NULL);
        lv_refr_now(lv_display_get_default());
        snprintf(tag, sizeof(tag), "m21-guide-tour-%d", (int)i + 1);
        test_ui_dump_ppm(tag, w, h);
        PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    }
    ps_guide_tour_show_slide(99);
    PS_CHECK(ps_guide_tour_slide() == 3);
    ps_guide_tour_show_slide(-4);
    PS_CHECK(ps_guide_tour_slide() == 0);
    ps_guide_tour_close();
    lv_obj_update_layout(layer);
    PS_CHECK(!ps_guide_tour_active());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}

void check_m21_wizard_finish_tour(void) {
    ps_ui_model model;
    lv_obj_t *layer;

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    if (ps_wizard_active())
        ps_wizard_close();
    if (ps_guide_tour_active())
        ps_guide_tour_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);

    ps_wizard_guide_reset();
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(5);
    PS_CHECK(ps_wizard_step() == 5);
    PS_CHECK(ps_wizard_guide_enabled());
    lv_obj_update_layout(layer);
    lv_obj_t *finish = test_ui_find_label_text(layer, LV_SYMBOL_OK " Finish & Save", false);
    PS_CHECK(finish != NULL);
    if (finish)
        lv_obj_send_event(lv_obj_get_parent(finish), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(20);
    PS_CHECK(!ps_wizard_active());
    PS_CHECK(ps_guide_tour_active());
    PS_CHECK(ps_guide_tour_slide() == 0);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "1/4", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Quick Controls & Graph", false) != NULL);
    ps_guide_tour_close();
    lv_obj_update_layout(layer);
    PS_CHECK(!ps_guide_tour_active());
    lv_obj_clean(lv_layer_top());
}

void check_m21_wizard_job_notice(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model off;
    lv_obj_t *layer;
    lv_obj_t *notice;

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    if (ps_wizard_active())
        ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);

    off = model;
    off.caps.flags &= ~PS_CAP_JOB_QUEUE;
    off.modules &= ~(1u << PS_MODULE_JOB_QUEUE);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(5);
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    notice = test_ui_find_label_text(layer, "Job Queue disabled in moonraker.conf", true);
    PS_CHECK(notice != NULL && effectively_visible(notice));
    if (notice) {
        lv_area_t label_area;
        lv_area_t layer_area;
        lv_obj_get_coords(notice, &label_area);
        lv_obj_get_coords(layer, &layer_area);
        PS_CHECK(label_area.x1 >= layer_area.x1 && label_area.x2 <= layer_area.x2);
        PS_CHECK(label_area.y1 >= layer_area.y1 && label_area.y2 <= layer_area.y2);
        PS_CHECK(lv_obj_get_width(notice) > 0 && lv_obj_get_height(notice) > 0);
    }
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-wizard-job-notice", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(5);
    lv_obj_update_layout(ps_ui_layer());
    PS_CHECK(test_ui_find_label_text(ps_ui_layer(), "Job Queue disabled in moonraker.conf", true) ==
             NULL);
    ps_wizard_close();
    lv_obj_clean(lv_layer_top());
}
