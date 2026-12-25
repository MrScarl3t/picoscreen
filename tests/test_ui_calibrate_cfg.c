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
#include "ui/screens/ps_console_calibrate_int.h"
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

static void fill_calibration(ps_ui_model *model) {
    ps_calibration *cal = &model->cal;
    memset(cal, 0, sizeof(*cal));
    cal->seen = true;
    cal->bed_mesh_present = true;
    cal->mesh_min_valid = true;
    cal->mesh_max_valid = true;
    cal->mesh_count_valid = true;
    cal->mesh_min_x = 10.0f;
    cal->mesh_min_y = 10.0f;
    cal->mesh_max_x = 246.0f;
    cal->mesh_max_y = 246.0f;
    cal->probe_count_x = 7;
    cal->probe_count_y = 7;
    snprintf(cal->mesh_algorithm, sizeof(cal->mesh_algorithm), "%s", "bicubic");
    cal->input_shaper_present = true;
    cal->shaper_x_valid = true;
    cal->shaper_y_valid = true;
    snprintf(cal->shaper_type_x, sizeof(cal->shaper_type_x), "%s", "mzv");
    snprintf(cal->shaper_type_y, sizeof(cal->shaper_type_y), "%s", "mzv");
    cal->shaper_freq_x = 54.6f;
    cal->shaper_freq_y = 47.0f;
    cal->probe_present = true;
    cal->probe_z_valid = true;
    snprintf(cal->probe_section, sizeof(cal->probe_section), "%s", "load_cell_probe");
    cal->probe_z_offset = 0.0f;
    cal->extruder_present = true;
    snprintf(cal->extruder_control, sizeof(cal->extruder_control), "%s", "mpc");
    cal->bed_present = true;
    snprintf(cal->bed_control, sizeof(cal->bed_control), "%s", "pid");
    cal->bed_pid_valid = true;
    cal->pid_kp = 18.742f;
    cal->pid_ki = 0.289f;
    cal->pid_kd = 304.317f;
}

typedef struct calibration_capture {
    unsigned calls;
    ps_command_intent intent;
} calibration_capture;

static ps_err_t capture_calibration(const ps_command_intent *intent, void *user) {
    calibration_capture *capture = user;
    capture->calls++;
    capture->intent = *intent;
    return PS_OK;
}

void check_m21_calibrate_cfg(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model empty;
    calibration_capture capture = {0};
    lv_obj_t *content;
    test_ui_fill_live(&model, false, true);
    fill_calibration(&model);
    model.control_enabled = true;
    model.caps.flags |= PS_CAP_RESONANCE_TESTER | PS_CAP_SCREWS_TILT;
    ps_ui_intent_set_sink(capture_calibration, &capture);
    ps_ui_intent_set_control(true);
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(2);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    test_ui_click_label_button(content, "Bed Mesh");
    lv_obj_update_layout(content);
    PS_CHECK(test_ui_find_label_text(content, "Mesh 10.0,10.0 to 246.0,246.0 mm", true) != NULL);
    test_ui_click_label_button(content, "Input Shaper");
    lv_obj_update_layout(content);
    PS_CHECK(test_ui_find_label_text(content, "mzv @ 54.6 Hz", true) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "mzv @ 47.0 Hz", true) != NULL);
    test_ui_click_label_button(content, "Calibrate X");
    PS_CHECK(capture.calls == 0);
    test_ui_click_label_button(ps_ui_layer(), "Calibrate");
    PS_CHECK(capture.calls == 1 && capture.intent.kind == PS_INTENT_INPUT_SHAPER &&
             capture.intent.confirmed && capture.intent.data.shaper.axis == 'X');
    test_ui_click_label_button(content, "Probe & Sheets");
    lv_obj_update_layout(content);
    PS_CHECK(test_ui_find_label_text(content, "Z-offset +0.000 mm", true) != NULL);
    test_ui_click_label_button(content, "Screws Tilt");
    test_ui_click_label_button(ps_ui_layer(), "Confirm");
    PS_CHECK(capture.calls == 2 && capture.intent.kind == PS_INTENT_SCREWS_TILT_CALCULATE);
    test_ui_click_label_button(content, "PID / MPC & Level");
    lv_obj_update_layout(content);
    PS_CHECK(test_ui_find_label_text(content, "printer.cfg control: mpc", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "printer.cfg: pid", true) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-calibrate", w, h);
    if (getenv("PS_UI_CAPTURE_THEME")) {
        lv_obj_t *chamber = test_ui_find_label_text(content, "Chamber", false);
        PS_CHECK(chamber != NULL);
        if (chamber) {
            lv_obj_t *card = chamber;
            for (unsigned i = 0; i < 4; i++)
                card = lv_obj_get_parent(card);
            lv_obj_scroll_to_view_recursive(card, LV_ANIM_OFF);
            lv_obj_update_layout(content);
            lv_refr_now(NULL);
            test_ui_dump_ppm("m21-calibrate-chamber", w, h);
        }
    }
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    test_ui_click_label_button(content, "Tune all");
    PS_CHECK(capture.calls == 2);
    test_ui_click_label_button(ps_ui_layer(), "Start sequential tuning");
    PS_CHECK(capture.calls == 3 && capture.intent.kind == PS_INTENT_TUNE_ALL_HEATERS &&
             capture.intent.confirmed && capture.intent.data.tune_all.count == 3);
    PS_CHECK(capture.intent.data.tune_all.jobs[0].target == PS_HEATER_TOOLHEAD &&
             capture.intent.data.tune_all.jobs[0].mpc);
    PS_CHECK(capture.intent.data.tune_all.jobs[1].target == PS_HEATER_BED &&
             !capture.intent.data.tune_all.jobs[1].mpc);

    {
        ps_ui_model heater_model;
        test_ui_fill_live(&heater_model, false, true);
        fill_calibration(&heater_model);
        heater_model.firmware = PS_FIRMWARE_KALICO;
        heater_model.caps.flags |=
            PS_CAP_MPC | PS_CAP_TOOLHEAD | PS_CAP_HEATER_BED | PS_CAP_CHAMBER;
        heater_model.snap.chamber.target_c = 90.0f;
        ps_calibrate_heaters_begin(&heater_model);
        PS_CHECK(ps_calibrate_heater_target_value(PS_HEATER_CHAMBER) ==
                 (int32_t)PS_INTENT_MAX_CHAMBER_C);
        PS_CHECK(ps_calibrate_heater_use_mpc(&heater_model, PS_HEATER_TOOLHEAD));
        heater_model.caps.flags &= ~(uint32_t)PS_CAP_MPC;
        ps_calibrate_heaters_begin(&heater_model);
        PS_CHECK(!ps_calibrate_heater_use_mpc(&heater_model, PS_HEATER_TOOLHEAD));
    }
    {
        static const char *lock = "[policy]\nlock_settings = features.active_sheet\n";
        PS_CHECK(ps_policy_parse(lock, strlen(lock)) == PS_OK);
        lv_obj_clean(lv_layer_top());
        ps_ui_build(lv_screen_active(), &model);
        ps_ui_show_screen(PS_SCREEN_ID_console);
        lv_obj_update_layout(ps_shell_content());
        content = ps_shell_content();
        test_ui_click_label_button(content, "Probe & Sheets");
        lv_obj_update_layout(content);
        lv_obj_t *sheet = test_ui_find_label_text(content, "Textured PEI  +0.000 mm", false);
        PS_CHECK(sheet != NULL && lv_obj_has_state(lv_obj_get_parent(sheet), LV_STATE_DISABLED));
        test_ui_click_label_button(content, "Textured PEI  +0.000 mm");
        PS_CHECK(capture.calls == 3);
        ps_policy_reset();
    }

    empty = model;
    empty.caps.flags &= ~(uint32_t)(PS_CAP_RESONANCE_TESTER | PS_CAP_SCREWS_TILT);
    memset(&empty.cal, 0, sizeof(empty.cal));
    test_ui_click_label_button(content, "Input Shaper");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &empty);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    test_ui_click_label_button(content, "Input Shaper");
    lv_obj_update_layout(content);
    PS_CHECK(test_ui_find_label_text(content, "Not calibrated in printer.cfg", true) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Resonance test unavailable", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Calibrate X", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "Screws Tilt", false) == NULL);
    lv_refr_now(NULL);
    test_ui_dump_ppm("console-calibrate-unavailable", w, h);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
}
