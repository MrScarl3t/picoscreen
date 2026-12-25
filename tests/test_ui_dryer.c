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

void check_m19_dryer(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model off;
    gcode_capture cap;
    lv_obj_t *layer;

    ps_modal_dryer_reset();
    test_ui_fill_live(&model, false, true);
    model.caps.flags |= PS_CAP_DRYER;
    model.active_screen = PS_SCREEN_ID_home;

    off = model;
    off.caps.flags &= ~PS_CAP_DRYER;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_dryer_open(layer);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "No filament dryer configured", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer", false) == NULL);
    lv_obj_clean(layer);

    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    memset(&cap, 0, sizeof(cap));
    ps_ui_intent_set_sink(sink_capture_gcode, &cap);
    ps_modal_dryer_open(layer);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "PLA 45°C 4h", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "PETG/TPU 55°C 6h", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "ABS/ASA 65°C 6h", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "PA/PC 75°C 8h", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Start", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Cancel", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-dryer", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    test_ui_click_label_button(layer, "PETG/TPU 55°C 6h");
    test_ui_click_label_button(layer, "Start");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(cap.text, "DRYER_START TEMP=55 DURATION=360") == 0);
    PS_CHECK(cap.completion_tag != 0 && !ps_modal_dryer_is_drying());
    ps_modal_dryer_command_completed(cap.completion_tag + 1, PS_OK);
    PS_CHECK(!ps_modal_dryer_is_drying());
    ps_modal_dryer_command_completed(cap.completion_tag, PS_OK);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer started: PETG/TPU (55°C - 6h)",
                                     false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer", false) == NULL);
    PS_CHECK(ps_modal_dryer_is_drying());
    PS_CHECK(ps_modal_dryer_temp_c() == 55);
    test_ui_advance_ms(20);

    ps_modal_dryer_open(layer);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Drying PETG/TPU", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Stop dryer", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "PLA 45°C 4h", false) == NULL);
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer", false) == NULL);
    PS_CHECK(ps_modal_dryer_is_drying());

    ps_modal_dryer_open(layer);
    lv_obj_update_layout(layer);
    test_ui_click_label_button(layer, "Stop dryer");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 2 && cap.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(cap.text, "DRYER_STOP") == 0);
    PS_CHECK(ps_modal_dryer_is_drying());
    ps_modal_dryer_command_completed(cap.completion_tag, PS_ERR_PROTOCOL);
    PS_CHECK(ps_modal_dryer_is_drying());
    ps_modal_dryer_open(layer);
    test_ui_click_label_button(layer, "Stop dryer");
    PS_CHECK(cap.calls == 3 && strcmp(cap.text, "DRYER_STOP") == 0);
    ps_modal_dryer_command_completed(cap.completion_tag, PS_OK);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer stopped", false) != NULL);
    PS_CHECK(!ps_modal_dryer_is_drying());
    PS_CHECK(ps_modal_dryer_temp_c() == 0);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer", false) == NULL);
    test_ui_advance_ms(20);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());

#if PS_TIER_ID >= 3
    check_m19_spools_toolbar(w, h);
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m19-dryer-spools", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Dryer", false) != NULL);

    ps_ui_intent_set_control(true);
    memset(&cap, 0, sizeof(cap));
    ps_ui_intent_set_sink(sink_capture_gcode, &cap);
    test_ui_click_label_button(ps_shell_content(), "Dryer");
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer", false) != NULL);
    test_ui_click_label_button(layer, "Start");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(cap.text, "DRYER_START TEMP=45 DURATION=240") == 0);
    ps_modal_dryer_command_completed(cap.completion_tag, PS_OK);
    PS_CHECK(test_ui_find_label_text(layer, "Filament Dryer started: PLA (45°C - 4h)", false) !=
             NULL);
    test_ui_advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Drying 45°C", false) != NULL);

    test_ui_click_label_button(ps_shell_content(), "Drying 45°C");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Stop dryer", false) != NULL);
    test_ui_click_label_button(layer, "Stop dryer");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 2 && strcmp(cap.text, "DRYER_STOP") == 0);
    ps_modal_dryer_command_completed(cap.completion_tag, PS_OK);
    test_ui_advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Dryer", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Drying 45°C", false) == NULL);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());

    off = model;
    off.caps.flags &= ~PS_CAP_DRYER;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Dryer", false) == NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Drying 45°C", false) == NULL);
    lv_obj_clean(lv_layer_top());
#endif
    ps_modal_dryer_reset();
}
