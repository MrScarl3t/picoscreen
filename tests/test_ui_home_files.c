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

void check_home_overview_modes(int32_t w, int32_t h) {
    static const char *const tags[] = {"none", "status", "actions", "system"};
    for (int mode = 0; mode <= 3; mode++) {
        ps_ui_model model;
        test_ui_fill_live(&model, false, true);
        model.show_graph = false;
        model.overview_mode = mode;
        model.active_screen = PS_SCREEN_ID_home;
        lv_obj_clean(lv_layer_top());
        ps_ui_build(lv_screen_active(), &model);
        ps_ui_show_screen(PS_SCREEN_ID_home);
        lv_obj_update_layout(ps_shell_content());
        lv_refr_now(lv_display_get_default());
        char tag[48];
        snprintf(tag, sizeof(tag), "m16-home-overview-%s", tags[mode]);
        test_ui_dump_ppm(tag, w, h);
        PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
        lv_obj_t *content = ps_shell_content();
        PS_CHECK(test_ui_find_label_text(content, "Move / Home", false) != NULL);
        if (mode == 1) {
            PS_CHECK(test_ui_find_label_text(content, "Ready", false) != NULL);
            PS_CHECK(test_ui_find_label_text(content, "Kalico", false) != NULL);
        } else if (mode == 2) {
            PS_CHECK(test_ui_find_label_text(content, "Quick actions", false) != NULL);
            PS_CHECK(test_ui_find_label_text(content, "Lock screen", false) != NULL);
        } else if (mode == 3) {
            PS_CHECK(test_ui_find_label_text(content, "Host status", false) != NULL);
            PS_CHECK(test_ui_find_label_text(content, "Host health", false) != NULL);
        }
    }
}

void mock_folder_files(ps_ui_model *model) {
    static const char *const paths[] = {"calibration/cube.gcode", "calibration/test.gcode",
                                        "root.gcode", "sub/deep/part.gcode"};
    static const char *const names[] = {"cube.gcode", "test.gcode", "root.gcode", "part.gcode"};
    model->file_count = 4;
    for (uint8_t i = 0; i < model->file_count; i++) {
        snprintf(model->files[i].name, sizeof(model->files[i].name), "%s", names[i]);
        snprintf(model->files[i].path, sizeof(model->files[i].path), "%s", paths[i]);
        snprintf(model->files[i].filament_type, sizeof(model->files[i].filament_type), "PLA");
        model->files[i].size = 100000u + (uint64_t)i * 1000u;
        model->files[i].modified = 1700000000 + (int64_t)i * 100;
        model->files[i].minutes = 30u + (uint32_t)i;
        model->files[i].grams = 20.0f + (float)i;
    }
}

void check_print_folders(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model stale;
    test_ui_fill_live(&model, false, true);
    mock_folder_files(&model);
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_print_folders_sync(&model);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-folders-root", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(strcmp(ps_print_folder_current(), "") == 0);
    lv_obj_t *content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "Root", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "calibration", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "sub", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Folder \xE2\x80\xA2 2 files", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "root", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "root.gcode", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "cube", false) == NULL);

    lv_obj_t *cal = test_ui_find_label_text(content, "calibration", false);
    PS_CHECK(cal != NULL);
    if (cal) {
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(cal)));
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    }
    test_ui_advance_ms(1);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(strcmp(ps_print_folder_current(), "calibration") == 0);
    lv_obj_t *after = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(after, "Root", false) == NULL);
    lv_obj_t *crumb = test_ui_find_label_text(after, LV_SYMBOL_LEFT " calibration", false);
    PS_CHECK(crumb != NULL);
    PS_CHECK(test_ui_find_label_text(after, "cube", false) != NULL);
    PS_CHECK(test_ui_find_label_text(after, "test", false) != NULL);
    PS_CHECK(test_ui_find_label_text(after, "cube.gcode", false) == NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-folders-calibration", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    if (crumb)
        lv_obj_send_event(lv_obj_get_parent(crumb), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(1);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(strcmp(ps_print_folder_current(), "") == 0);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), LV_SYMBOL_LEFT " calibration", false) ==
             NULL);

    stale = model;
    stale.file_count = 1;
    snprintf(stale.files[0].name, sizeof(stale.files[0].name), "%s", "root.gcode");
    snprintf(stale.files[0].path, sizeof(stale.files[0].path), "%s", "root.gcode");
    ps_print_folders_sync(&stale);
    PS_CHECK(strcmp(ps_print_folder_current(), "") == 0);
    lv_obj_clean(lv_layer_top());
}
