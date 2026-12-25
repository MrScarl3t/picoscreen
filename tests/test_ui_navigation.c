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

void check_m17_keyboard(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *input;
    lv_obj_t *toggle;
    lv_obj_t *label;
    lv_obj_t *pad = NULL;
    lv_area_t pad_before;
    lv_area_t pad_after;
    lv_area_t input_before;
    lv_area_t input_after;
    int32_t sw;
    int32_t sh;
    test_ui_fill_live(&model, false, true);
    fprintf(stderr, "kb start\n");
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(0);
    fprintf(stderr, "kb tab0\n");
    lv_obj_clean(lv_layer_top());
    fprintf(stderr, "kb clean\n");
    ps_ui_build(lv_screen_active(), &model);
    fprintf(stderr, "kb build\n");
    ps_ui_show_screen(PS_SCREEN_ID_console);
    fprintf(stderr, "kb show\n");
    lv_obj_update_layout(ps_shell_content());
    fprintf(stderr, "kb layout1\n");
    content = ps_shell_content();
    input = test_ui_find_textarea(content);
    PS_CHECK(input != NULL);
    if (!input)
        return;
    toggle = test_ui_find_label_text(content, LV_SYMBOL_KEYBOARD, false);
    PS_CHECK(toggle != NULL);
    if (!toggle)
        return;
    lv_obj_send_event(lv_obj_get_parent(toggle), LV_EVENT_CLICKED, NULL);
    fprintf(stderr, "kb toggled\n");
    lv_obj_update_layout(content);
    fprintf(stderr, "kb layout2\n");
    PS_CHECK(effectively_visible(input));
    label = test_ui_find_label_text(content, "Shift", false);
    PS_CHECK(label != NULL);
    if (label) {
        pad = lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(label)));
        lv_obj_get_coords(pad, &pad_before);
        lv_obj_get_coords(input, &input_before);
        sw = lv_display_get_horizontal_resolution(NULL);
        sh = lv_display_get_vertical_resolution(NULL);
        PS_CHECK(pad_before.x1 >= 0 && pad_before.x2 < sw);
        PS_CHECK(pad_before.y1 >= input_before.y2);
        PS_CHECK(pad_before.y2 < sh);
    }
    label = test_ui_find_label_text(content, "Connected to Moonraker", true);
    PS_CHECK(label != NULL && effectively_visible(label));
    if (label) {
        lv_obj_t *log = lv_obj_get_parent(label);
        lv_area_t log_area, input_area;
        lv_obj_get_coords(log, &log_area);
        lv_obj_get_coords(input, &input_area);
        PS_CHECK(log_area.y1 >= 0 && log_area.y2 < input_area.y1);
        PS_CHECK(lv_obj_get_height(log) > 0);
    }

    test_ui_click_label_button(content, "Shift");
    fprintf(stderr, "kb shift\n");
    test_ui_click_label_button(content, "B");
    test_ui_click_label_button(content, "E");
    test_ui_click_label_button(content, "D");
    PS_CHECK(strcmp(lv_textarea_get_text(input), "BED") == 0);
    test_ui_click_label_button(content, "123#");
    test_ui_click_label_button(content, "_");
    PS_CHECK(strcmp(lv_textarea_get_text(input), "BED_") == 0);
    fprintf(stderr, "kb keys\n");
    lv_obj_update_layout(content);
    fprintf(stderr, "kb layout3\n");
    PS_CHECK(test_ui_find_label_text(content, "BED_MESH_CALIBRATE", false) != NULL);
    if (pad) {
        lv_obj_get_coords(pad, &pad_after);
        lv_obj_get_coords(input, &input_after);
        PS_CHECK(pad_before.y1 == pad_after.y1);
        PS_CHECK(input_before.y1 == input_after.y1);
        PS_CHECK(input_before.y2 == input_after.y2);
    }
    lv_refr_now(lv_display_get_default());
    fprintf(stderr, "kb refr\n");
    test_ui_dump_ppm("m17-keyboard", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    lv_obj_clean(lv_layer_top());
}

int checked_tab_count(lv_obj_t *content) {
    static const char *const NAMES[] = {"Terminal", "Tune", "Calibrate", "Macros"};
    lv_obj_t *bar = NULL;
    int count = 0;
    for (int i = 0; i < 4; i++) {
        lv_obj_t *label = test_ui_find_label_text(content, NAMES[i], false);
        lv_obj_t *chip = label ? lv_obj_get_parent(label) : NULL;
        if (!chip)
            continue;
        if (!bar)
            bar = lv_obj_get_parent(chip);
        if (lv_obj_has_state(chip, LV_STATE_CHECKED))
            count++;
    }
    (void)bar;
    return count;
}

void check_m17_console_tabs(void) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *label;
    test_ui_fill_live(&model, false, true);
    model.caps.flags |= PS_CAP_RESONANCE_TESTER;
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(checked_tab_count(content) == 1);
    label = test_ui_find_label_text(content, "STATUS", false);
    PS_CHECK(label != NULL && effectively_visible(label));

    test_ui_click_label_button(content, "Tune");
    lv_obj_update_layout(content);
    PS_CHECK(checked_tab_count(content) == 1);
    PS_CHECK(lv_obj_has_state(lv_obj_get_parent(test_ui_find_label_text(content, "Tune", false)),
                              LV_STATE_CHECKED));
    PS_CHECK(!lv_obj_has_state(
        lv_obj_get_parent(test_ui_find_label_text(content, "Terminal", false)), LV_STATE_CHECKED));
    label = test_ui_find_label_text(content, "STATUS", false);
    PS_CHECK(label == NULL);
    test_ui_click_label_button(content, "Macros");
    lv_obj_update_layout(content);
    PS_CHECK(checked_tab_count(content) == 1);
    test_ui_click_label_button(content, "Terminal");
    lv_obj_update_layout(content);
    PS_CHECK(checked_tab_count(content) == 1);

    test_ui_click_label_button(content, "Calibrate");
    lv_obj_update_layout(content);
    test_ui_click_label_button(content, "Input Shaper");
    lv_obj_update_layout(content);
    label = test_ui_find_label_text(content, "Calibrate X", false);
    PS_CHECK(label != NULL && effectively_visible(label));

    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    label = test_ui_find_label_text(content, "Calibrate X", false);
    PS_CHECK(label != NULL && effectively_visible(label));

    test_ui_click_label_button(content, "Tune");
    lv_obj_update_layout(content);
    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    label = test_ui_find_label_text(content, "Speed factor", false);
    PS_CHECK(label != NULL && effectively_visible(label));

    ps_console_show_tab(0);
    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    label = test_ui_find_label_text(content, "Speed factor", false);
    PS_CHECK(label == NULL);
    lv_obj_clean(lv_layer_top());
}

void check_tab_memory_and_retap(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    mock_folder_files(&model);
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_print_folders_sync(&model);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_console, 1);
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *cal = test_ui_find_label_text(ps_shell_content(), "calibration", false);
    PS_CHECK(cal != NULL);
    if (cal) {
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(cal)));
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        test_ui_advance_ms(1);
        lv_obj_update_layout(ps_shell_content());
    }
    PS_CHECK(strcmp(ps_print_folder_current(), "calibration") == 0);

    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_screen_subtab(PS_SCREEN_ID_console) == 1);
    PS_CHECK(checked_tab_count(ps_shell_content()) == 1);
    lv_obj_t *tune = test_ui_find_label_text(ps_shell_content(), "Tune", false);
    PS_CHECK(tune != NULL && lv_obj_has_state(lv_obj_get_parent(tune), LV_STATE_CHECKED));
    ps_ui_show_screen(PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_DISPLAY);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_FILES);
    PS_CHECK(strcmp(ps_print_folder_current(), "calibration") == 0);

    ps_ui_tab_root(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_FILES);
    PS_CHECK(strcmp(ps_print_folder_current(), "") == 0);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "calibration", false) != NULL);

    /* Console sub-tab double-tap within 450 ms jumps back to Terminal. */
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *tune_chip = test_ui_find_label_text(ps_shell_content(), "Tune", false);
    PS_CHECK(tune_chip != NULL);
    if (tune_chip) {
        lv_obj_t *chip = lv_obj_get_parent(tune_chip);
        lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
        lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_screen_subtab(PS_SCREEN_ID_console) == 0);
    PS_CHECK(checked_tab_count(ps_shell_content()) == 1);
    lv_obj_t *term = test_ui_find_label_text(ps_shell_content(), "Terminal", false);
    PS_CHECK(term != NULL && lv_obj_has_state(lv_obj_get_parent(term), LV_STATE_CHECKED));
    lv_obj_t *status = test_ui_find_label_text(ps_shell_content(), "STATUS", false);
    PS_CHECK(status != NULL && effectively_visible(status));

    /* Sidebar re-tap on System jumps from Display subpage to the hub. */
    ps_system_section_set(PS_SYS_DISPLAY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *shell_root = lv_obj_get_parent(ps_shell_content());
    lv_obj_t *sys_label = test_ui_find_label_text(shell_root, "System", false);
    PS_CHECK(sys_label != NULL);
    if (sys_label)
        lv_obj_send_event(lv_obj_get_parent(sys_label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_COUNT);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "System Settings", false) != NULL);

    ps_ui_set_screen_subtab(PS_SCREEN_ID_console, 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_home, 0);
    lv_obj_clean(lv_layer_top());
}
