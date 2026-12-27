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

#include "config/ps_cfg.h"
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
#include "ui/screens/ps_console_commands.h"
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

void check_m21_macros_tab(int32_t w, int32_t h) {
    ps_ui_model model;
    gcode_capture capture = {0};
    lv_obj_t *content;
    lv_obj_t *label;
    test_ui_fill_live(&model, false, true);
    model.control_enabled = true;
    model.caps.object_count = 4;
    snprintf(model.caps.objects[0], sizeof(model.caps.objects[0]), "%s", "gcode_macro USER_MACRO");
    snprintf(model.caps.objects[1], sizeof(model.caps.objects[1]), "%s", "gcode_macro _INTERNAL");
    snprintf(model.caps.objects[2], sizeof(model.caps.objects[2]), "gcode_macro HOME_SAFE");
    snprintf(model.caps.objects[3], sizeof(model.caps.objects[3]), "gcode_macro USER BAD");
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(3);
    lv_obj_clean(lv_layer_top());
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &capture);
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(checked_tab_count(content) == 1);
    label = test_ui_find_label_text(content, "USER_MACRO", false);
    PS_CHECK(label != NULL && effectively_visible(label));
    PS_CHECK(test_ui_find_label_text(content, "_INTERNAL", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "USER BAD", false) == NULL);
    label = test_ui_find_label_text(content, "STATUS", false);
    PS_CHECK(label == NULL || !effectively_visible(label));
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-macros", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    test_ui_click_label_button(content, "Internal macros: Off");
    lv_obj_update_layout(content);
    label = test_ui_find_label_text(content, "_INTERNAL", false);
    PS_CHECK(label != NULL && effectively_visible(label));
    test_ui_click_label_button(content, "USER_MACRO");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(strcmp(capture.text, "USER_MACRO") == 0);
    lv_obj_t *search = test_ui_find_textarea(content);
    PS_CHECK(search != NULL);
    if (search) {
        test_ui_click_label_button(content, LV_SYMBOL_KEYBOARD);
        test_ui_click_label_button(content, "h");
        PS_CHECK(strcmp(lv_textarea_get_text(search), "h") == 0);
        test_ui_click_label_button(content, LV_SYMBOL_KEYBOARD);
        lv_textarea_set_text(search, "unmatched");
        PS_CHECK(test_ui_find_label_text(content, PS_UI_TR(macro_no_matches), false) != NULL);
        PS_CHECK(test_ui_find_label_text(content, "USER_MACRO", false) == NULL);
        lv_textarea_set_text(search, "hOmE");
        lv_obj_update_layout(content);
        PS_CHECK(test_ui_find_label_text(content, "HOME_SAFE", false) != NULL);
        test_ui_click_label_button(content, "HOME_SAFE");
        PS_CHECK(capture.calls == 1);
        test_ui_click_label_button(ps_ui_layer(), "Cancel");
        PS_CHECK(capture.calls == 1);
        test_ui_click_label_button(content, "HOME_SAFE");
        test_ui_click_label_button(ps_ui_layer(), "Confirm");
        PS_CHECK(capture.calls == 2 && strcmp(capture.text, "HOME_SAFE") == 0);
        lv_textarea_set_text(search, "");
        lv_obj_send_event(search, LV_EVENT_VALUE_CHANGED, NULL);
    }

    model.snap.state = PS_PRINT_PRINTING;
    ps_ui_set_model(&model);
    content = ps_shell_content();
    label = test_ui_find_label_text(content, "USER_MACRO", false);
    PS_CHECK(label && lv_obj_has_state(lv_obj_get_parent(label), LV_STATE_DISABLED));
    test_ui_click_label_button(content, "USER_MACRO");
    PS_CHECK(capture.calls == 2);
    PS_CHECK(test_ui_find_label_text(content, "Macros are available when the printer is idle",
                                     false) != NULL);

    test_ui_click_label_button(content, "Internal macros: On");
    model.snap.state = PS_PRINT_STANDBY;
    model.caps.object_count = 0;
    ps_ui_set_model(&model);
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, PS_UI_TR(macro_empty), false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Internal macros: Off", false) == NULL);
    lv_obj_update_layout(content);
    lv_refr_now(NULL);
    test_ui_dump_ppm("console-macros-empty", w, h);
    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_set_model(&model);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Printer connection unavailable", false) !=
             NULL);
    lv_refr_now(NULL);
    test_ui_dump_ppm("console-macros-offline", w, h);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
}

typedef struct useful_commands_capture {
    gcode_capture gcode;
    ps_err_t error;
    unsigned updates;
} useful_commands_capture;

static ps_err_t capture_useful_command(const ps_command_intent *intent, void *user) {
    useful_commands_capture *capture = user;
    (void)sink_capture_gcode(intent, &capture->gcode);
    return capture->error;
}

static void capture_usage_update(void *user) {
    useful_commands_capture *capture = user;
    capture->updates++;
}

static void check_quick_label(lv_obj_t *row, int32_t index, const char *name) {
    lv_obj_t *chip = lv_obj_get_child(row, index);
    lv_obj_t *label = chip ? lv_obj_get_child(chip, 0) : NULL;
    PS_CHECK(label && strcmp(lv_label_get_text(label), name) == 0);
}

static lv_obj_t *terminal_quick_row(lv_obj_t *input) {
    if (!input)
        return NULL;
    lv_obj_t *field = lv_obj_get_parent(input);
    lv_obj_t *input_row = lv_obj_get_parent(field);
    return lv_obj_get_child(lv_obj_get_parent(input_row), 1);
}

static void enter_command(lv_obj_t *input, const char *text, const char *action) {
    lv_textarea_set_text(input, text);
    lv_obj_send_event(input, LV_EVENT_READY, NULL);
    test_ui_click_label_button(lv_layer_top(), action);
}

void check_useful_commands(void) {
    ps_ui_model model;
    ps_settings settings, restored;
    useful_commands_capture capture = {0};
    char config[8192];
    size_t config_length = 0;
    ps_settings_defaults(&settings);
    test_ui_fill_live(&model, false, true);
    model.control_enabled = true;
    model.active_screen = PS_SCREEN_ID_console;
    model.caps.object_count = 1;
    snprintf(model.caps.objects[0], sizeof(model.caps.objects[0]), "gcode_macro USER_MACRO");

    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    ps_console_commands_attach(&settings.command_usage, capture_usage_update, &capture);
    ps_ui_intent_set_sink(capture_useful_command, &capture);
    ps_ui_intent_set_control(true);

    lv_obj_t *content = ps_shell_content();
    lv_obj_t *input = test_ui_find_textarea(content);
    lv_obj_t *quick = terminal_quick_row(input);
    PS_CHECK(quick != NULL);
    if (!quick)
        goto cleanup;
    lv_obj_update_layout(content);
    PS_CHECK(lv_obj_get_child_count(quick) == 0);
    lv_obj_t *status = test_ui_find_label_text(content, "STATUS", false);
    PS_CHECK(status && effectively_visible(status));
    test_ui_click_label_button(content, "STATUS");
    PS_CHECK(strcmp(lv_textarea_get_text(input), "STATUS") == 0);
    PS_CHECK(capture.gcode.calls == 0 && capture.updates == 0);

    enter_command(input, "M105", "Cancel");
    PS_CHECK(capture.gcode.calls == 0 && capture.updates == 0);
    capture.error = PS_ERR_IO;
    enter_command(input, "M105", "Confirm");
    PS_CHECK(capture.gcode.calls == 1 && capture.updates == 0);
    capture.error = PS_OK;
    enter_command(input, "M105", "Confirm");
    PS_CHECK(capture.gcode.calls == 2 && capture.gcode.completion_tag != 0);
    PS_CHECK(capture.updates == 0 && lv_obj_get_child_count(quick) == 0);
    ps_ui_intent_command_completed(capture.gcode.completion_tag, PS_ERR_PROTOCOL);
    enter_command(input, "M105", "Confirm");
    ps_ui_intent_command_completed(capture.gcode.completion_tag, PS_ERR_UNCERTAIN);
    PS_CHECK(capture.updates == 0 && lv_obj_get_child_count(quick) == 0);

    enter_command(input, "  g1x2.5y3 ; private-argument", "Confirm");
    PS_CHECK(capture.gcode.completion_tag != 0);
    ps_ui_intent_command_completed(capture.gcode.completion_tag, PS_OK);
    ps_ui_intent_command_completed(capture.gcode.completion_tag, PS_OK);
    PS_CHECK(capture.updates == 1 && lv_obj_get_child_count(quick) == 1);
    check_quick_label(quick, 0, "G1");
    lv_obj_update_layout(content);
    PS_CHECK(status && !effectively_visible(status));

    enter_command(input, " user_macro PARAM=private-argument", "Confirm");
    ps_ui_intent_command_completed(capture.gcode.completion_tag, PS_OK);
    PS_CHECK(capture.updates == 2 && lv_obj_get_child_count(quick) == 2);
    check_quick_label(quick, 0, "G1");
    check_quick_label(quick, 1, "USER_MACRO");
    test_ui_click_label_button(quick, "USER_MACRO");
    PS_CHECK(strcmp(lv_textarea_get_text(input), "USER_MACRO") == 0);
    PS_CHECK(capture.updates == 2);
    test_ui_click_label_button(content, "Macros");
    test_ui_click_label_button(content, "USER_MACRO");
    PS_CHECK(strcmp(capture.gcode.text, "USER_MACRO") == 0);
    ps_ui_intent_command_completed(capture.gcode.completion_tag, PS_OK);
    PS_CHECK(capture.updates == 3);

    PS_CHECK(ps_cfg_write(&settings, config, sizeof(config), &config_length) == PS_OK);
    PS_CHECK(config_length > 0 && strstr(config, "private-argument") == NULL);
    PS_CHECK(ps_cfg_parse(config, config_length, &restored, NULL) == PS_OK);
    ps_console_commands_attach(&restored.command_usage, NULL, NULL);
    test_ui_click_label_button(content, "Terminal");
    input = test_ui_find_textarea(content);
    quick = terminal_quick_row(input);
    PS_CHECK(quick != NULL);
    if (!quick)
        goto cleanup;
    PS_CHECK(lv_obj_get_child_count(quick) == 2);
    check_quick_label(quick, 0, "USER_MACRO");
    check_quick_label(quick, 1, "G1");

    model.caps.object_count = 0;
    ps_ui_set_model(&model);
    quick = terminal_quick_row(test_ui_find_textarea(ps_shell_content()));
    PS_CHECK(quick != NULL);
    if (!quick)
        goto cleanup;
    PS_CHECK(lv_obj_get_child_count(quick) == 1);
    check_quick_label(quick, 0, "G1");

    for (unsigned i = 0; i < 12; i++) {
        char name[PS_COMMAND_NAME_MAX];
        snprintf(name, sizeof(name), "M10%u", i);
        PS_CHECK(ps_command_usage_record(&restored.command_usage, name));
    }
    ps_console_commands_attach(&restored.command_usage, NULL, NULL);
    PS_CHECK(lv_obj_get_child_count(quick) == PS_CONSOLE_QUICK_MAX);
    check_quick_label(quick, 0, "G1");
    check_quick_label(quick, 9, "M106");

cleanup:
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_commands_attach(NULL, NULL, NULL);
    lv_obj_clean(lv_layer_top());
}
