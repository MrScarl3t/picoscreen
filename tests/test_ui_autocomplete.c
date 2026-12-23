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

void check_m17_autocomplete(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *input;
    lv_obj_t *chip_label;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    input = test_ui_find_textarea(ps_shell_content());
    PS_CHECK(input != NULL);
    if (!input)
        return;
    lv_textarea_set_text(input, "M1");
    lv_obj_send_event(input, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m17-autocomplete", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "M104", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "M190", false) != NULL);
    chip_label = test_ui_find_label_text(ps_shell_content(), "M104", false);
    if (chip_label)
        lv_obj_send_event(lv_obj_get_parent(chip_label), LV_EVENT_CLICKED, NULL);
    PS_CHECK(strcmp(lv_textarea_get_text(input), "M104") == 0);
    lv_obj_clean(lv_layer_top());
}

void check_m17_autocomplete_direct(void) {
    lv_obj_t *host;
    lv_obj_t *textarea;
    lv_obj_t *row;
    lv_obj_t *label;
    host = lv_obj_create(lv_layer_top());
    lv_obj_set_size(host, 420, 120);
    textarea = lv_textarea_create(host);
    lv_obj_set_size(textarea, 320, 40);
    row = ps_console_autocomplete_create(host, textarea, NULL);
    PS_CHECK(row != NULL);
    PS_CHECK(!lv_obj_is_hidden(row));
    PS_CHECK(lv_obj_get_child_count(row) == 0);

    lv_textarea_set_text(textarea, "G2");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(!lv_obj_is_hidden(row));
    PS_CHECK(lv_obj_get_child_count(row) > 0);
    label = test_ui_find_label_text(row, "G28", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    PS_CHECK(strcmp(lv_textarea_get_text(textarea), "G28") == 0);
    test_ui_advance_ms(1);
    PS_CHECK(lv_obj_get_child_count(row) == 0);

    lv_textarea_set_text(textarea, "M1");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(lv_obj_get_child_count(row) > 0);
    PS_CHECK(test_ui_find_label_text(row, "M104", false) != NULL);
    lv_textarea_set_text(textarea, "");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(lv_obj_get_child_count(row) == 0);

    lv_textarea_set_text(textarea, "g28");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(lv_obj_get_child_count(row) == 0);
    lv_textarea_set_text(textarea, "G28 ");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(lv_obj_get_child_count(row) == 0);
    lv_obj_delete(host);
}
