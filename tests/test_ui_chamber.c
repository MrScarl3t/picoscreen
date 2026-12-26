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

void check_m19_chamber(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model off;
    lv_obj_t *layer;

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "CHAMBER", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "38 \xC2\xB0", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-chamber", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_temp(layer, ps_ui_ctx_get(), "Chamber", PS_HEATER_CHAMBER, 40);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Chm", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "T0", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Bed", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-chamber-modal", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(ps_temp_open_dialog == NULL);

    off = model;
    off.caps.flags &= ~PS_CAP_CHAMBER;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "CHAMBER", false) == NULL);
    lv_obj_t *motors = test_ui_find_label_text(ps_shell_content(), "MOTORS", false);
    PS_CHECK(motors != NULL);
    if (motors) {
        lv_obj_t *body = lv_obj_get_parent(motors);
        PS_CHECK(test_ui_find_label_text(body, "--", false) != NULL);
        PS_CHECK(test_ui_find_label_text(body, "Unavailable", false) != NULL);
        PS_CHECK(!lv_obj_is_clickable(lv_obj_get_parent(body)));
    }
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "TOOLHEAD", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "BED", false) != NULL);

    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_temp(layer, ps_ui_ctx_get(), "Chamber", PS_HEATER_CHAMBER, 40);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Chm", false) == NULL);
    PS_CHECK(test_ui_find_label_text(layer, "T0", false) == NULL);
    PS_CHECK(ps_temp_open_dialog == NULL);

    lv_obj_clean(lv_layer_top());
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
}
