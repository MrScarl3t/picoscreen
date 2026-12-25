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

void check_screen_size_controls_800x480(void) {
    static const char *const labels[] = {"Screen Size", "Auto", "3.5\"", "4.3\"", "5.0\"", "7.0\""};
    static const char *const policy_text = "[policy]\nlock_settings = display.screen_diagonal_in\n";
    ps_ui_model model;
    setting_capture capture = {0};
    lv_obj_t *content;
    int calls_before;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.screen_diagonal_tenths = 0;
    /* Two panels can share a framebuffer resolution but differ in physical size. */
    ps_ui_set_panel_diagonal(58);
    ps_ui_build(lv_screen_active(), &model);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 58));
    model.screen_diagonal_tenths = 43;
    ps_ui_set_model(&model);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 43));
    ps_ui_set_panel_diagonal(0);
    model.screen_diagonal_tenths = 0;
    ps_system_section_set(PS_SYS_DISPLAY);
    ps_policy_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
        PS_CHECK(test_ui_find_label_text(content, labels[i], false) != NULL);

    ps_ui_set_setting_observer(capture_setting, &capture);
    test_ui_click_label_button(content, "4.3\"");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.kind == PS_UI_SETTING_SCREEN_DIAGONAL);
    PS_CHECK(capture.value == 43);
    PS_CHECK(ps_ui_model_get()->screen_diagonal_tenths == 43);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 43));
    PS_CHECK(ps_ui_m3_tokens_scale_pct() >= 120);
    test_ui_advance_ms(20);

    PS_CHECK(ps_policy_parse(policy_text, strlen(policy_text)) == PS_OK);
    ps_system_section_set(PS_SYS_DISPLAY);
    ps_ui_rebuild();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(segment_disabled_state(content, "4.3\"") == 1);
    PS_CHECK(segment_disabled_state(content, "5.0\"") == 1);
    calls_before = capture.calls;
    test_ui_click_label_button(content, "5.0\"");
    PS_CHECK(capture.calls == calls_before);
    PS_CHECK(ps_ui_model_get()->screen_diagonal_tenths == 43);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 43));
    ps_policy_reset();
    ps_ui_set_setting_observer(NULL, NULL);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_m3_tokens_set_scale_pct(100);
}

void check_wizard_screen_size_800x480(void) {
    static const char *const labels[] = {"Screen Size", "Auto", "3.5\"", "4.3\"", "5.0\"", "7.0\""};
    ps_ui_model model;
    setting_capture capture = {0};
    lv_obj_t *layer;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.screen_diagonal_tenths = 0;
    if (ps_wizard_active())
        ps_wizard_close();
    ps_policy_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(2);
    PS_CHECK(ps_wizard_step() == 2);
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
        PS_CHECK(test_ui_find_label_text(layer, labels[i], false) != NULL);

    ps_ui_set_setting_observer(capture_setting, &capture);
    test_ui_click_label_button(layer, "3.5\"");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.kind == PS_UI_SETTING_SCREEN_DIAGONAL);
    PS_CHECK(capture.value == 35);
    PS_CHECK(ps_ui_model_get()->screen_diagonal_tenths == 35);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 35));
    test_ui_advance_ms(20);
    ps_ui_set_setting_observer(NULL, NULL);
    ps_wizard_close();
    PS_CHECK(!ps_wizard_active());
    lv_obj_clean(lv_layer_top());
    ps_policy_reset();
    ps_system_section_set(PS_SYS_COUNT);
    ps_ui_m3_tokens_set_scale_pct(100);
}
