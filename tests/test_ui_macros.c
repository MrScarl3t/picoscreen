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

void check_m21_macros_tab(int32_t w, int32_t h) {
    ps_ui_model model;
    gcode_capture capture = {0};
    lv_obj_t *content;
    lv_obj_t *label;
    test_ui_fill_live(&model, false, true);
    model.caps.object_count = 2;
    snprintf(model.caps.objects[0], sizeof(model.caps.objects[0]), "%s", "gcode_macro USER_MACRO");
    snprintf(model.caps.objects[1], sizeof(model.caps.objects[1]), "%s", "gcode_macro _INTERNAL");
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(3);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(checked_tab_count(content) == 1);
    label = test_ui_find_label_text(content, "USER_MACRO", false);
    PS_CHECK(label != NULL && effectively_visible(label));
    PS_CHECK(test_ui_find_label_text(content, "_INTERNAL", false) == NULL);
    label = test_ui_find_label_text(content, "STATUS", false);
    PS_CHECK(label == NULL || !effectively_visible(label));
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-macros", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    test_ui_click_label_button(content, "Internal macros: Off");
    lv_obj_update_layout(content);
    label = test_ui_find_label_text(content, "_INTERNAL", false);
    PS_CHECK(label != NULL && effectively_visible(label));
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &capture);
    test_ui_click_label_button(content, "USER_MACRO");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(strcmp(capture.text, "USER_MACRO") == 0);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
}
