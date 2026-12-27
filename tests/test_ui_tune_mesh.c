/*
 * Purpose: Headless smoke test rendering every view at all five breakpoints.
 * Ownership: Test owns the display and framebuffer; no files are written.
 * Threading: Single-threaded; LVGL initialised once.
 * Lifetime: Malloc per size, freed after each size.
 * Related: ui/ps_ui.h, sim/ps_mock.c, layout/ps_breakpoint.h
 */
#include <math.h>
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
#include "ui/screens/ps_console_mesh.h"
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

typedef struct tune_capture {
    gcode_capture commands;
    ps_command_intent last;
} tune_capture;

static ps_err_t capture_tune(const ps_command_intent *intent, void *user) {
    tune_capture *capture = user;
    capture->last = *intent;
    return sink_capture_gcode(intent, &capture->commands);
}

static void check_tune_limit(const tune_capture *capture, int calls, ps_tune_limit kind,
                             float value) {
    PS_CHECK(capture->commands.calls == calls);
    PS_CHECK(capture->last.kind == PS_INTENT_TUNE_LIMIT);
    PS_CHECK(capture->last.data.tune_limit.kind == kind);
    PS_CHECK(fabsf(capture->last.data.tune_limit.value - value) < 0.0001f);
}

static bool control_disabled(lv_obj_t *root, const char *label) {
    lv_obj_t *text = test_ui_find_label_text(root, label, false);
    return text && lv_obj_has_state(lv_obj_get_parent(text), LV_STATE_DISABLED);
}

static lv_obj_t *segment_bar(lv_obj_t *root, const char *anchor) {
    lv_obj_t *label = test_ui_find_label_text(root, anchor, false);
    if (!label)
        return NULL;
    lv_obj_t *content = lv_obj_get_parent(label);
    lv_obj_t *tab = content ? lv_obj_get_parent(content) : NULL;
    lv_obj_t *rail = tab ? lv_obj_get_parent(tab) : NULL;
    lv_obj_t *bar = rail ? lv_obj_get_parent(rail) : NULL;
    if (bar && lv_obj_get_user_data(bar) && ps_ui_segment_item(bar, 0))
        return bar;
    return tab;
}

static void check_segment_selected(lv_obj_t *root, const char *anchor, const char *expected) {
    lv_obj_t *bar = segment_bar(root, anchor);
    PS_CHECK(bar != NULL);
    if (!bar)
        return;
    int checked = 0;
    bool expected_checked = false;
    lv_obj_t *chip;
    for (uint32_t i = 0; (chip = ps_ui_segment_item(bar, i)) != NULL; i++) {
        if (!lv_obj_has_state(chip, LV_STATE_CHECKED))
            continue;
        checked++;
        expected_checked = test_ui_find_label_text(chip, expected, false) != NULL;
    }
    PS_CHECK(checked == 1);
    PS_CHECK(expected_checked);
}

static void check_active_pane_opaque(lv_obj_t *root, const char *anchor, const char *visible) {
    lv_obj_t *bar = segment_bar(root, anchor);
    lv_obj_t *pane_root = bar ? lv_obj_get_parent(bar) : NULL;
    lv_obj_t *label = test_ui_find_label_text(root, visible, false);
    PS_CHECK(pane_root != NULL && label != NULL);
    if (!pane_root || !label)
        return;
    lv_obj_t *pane = label;
    while (pane && lv_obj_get_parent(pane) != pane_root)
        pane = lv_obj_get_parent(pane);
    PS_CHECK(pane != NULL);
    if (pane) {
        PS_CHECK(!lv_obj_is_hidden(pane));
        PS_CHECK(lv_obj_get_style_opa(pane, LV_PART_MAIN) == LV_OPA_COVER);
    }
}

void check_m17_tune(int32_t w, int32_t h) {
    ps_ui_model model;
    tune_capture capture = {0};
    lv_obj_t *content;
    lv_obj_t *card;
    test_ui_fill_live(&model, false, true);
    model.animations = false;
    model.firmware = PS_FIRMWARE_KALICO;
    model.caps.flags |= PS_CAP_MPC | PS_CAP_TOOLHEAD;
    model.control_enabled = true;
    model.caps.object_count = 1;
    snprintf(model.caps.objects[0], sizeof(model.caps.objects[0]), "extruder");
    model.snap.pressure_advance_valid = true;
    model.snap.pressure_advance = 0.04f;
    model.snap.max_accel_valid = true;
    model.snap.max_accel = 5000.0f;
    model.snap.max_velocity_valid = true;
    model.snap.max_velocity = 300.0f;
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(1);
    lv_obj_clean(lv_layer_top());
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(capture_tune, &capture);
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m17-tune", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_pa), "0.04") == 0);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_accel), "5000") == 0);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_velocity), "300.0") == 0);
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "0.04", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "5000", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "300.0", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Kalico MPC filament feedforward", false) == NULL);

    card = find_card_by_title(content, "Pressure advance");
    PS_CHECK(card != NULL);
    if (card) {
        lv_area_t card_area;
        lv_area_t val_area;
        lv_obj_t *val_label = test_ui_find_label_text(card, "0.04", false);
        lv_obj_update_layout(card);
        lv_obj_get_coords(card, &card_area);
        if (val_label) {
            lv_obj_get_coords(val_label, &val_area);
            PS_CHECK(val_area.y1 >= card_area.y1 && val_area.y2 <= card_area.y2);
        }
        test_ui_click_label_button(card, "-");
        check_tune_limit(&capture, 1, PS_TUNE_PRESSURE_ADVANCE, 0.03f);
        test_ui_click_label_button(card, "+");
        check_tune_limit(&capture, 2, PS_TUNE_PRESSURE_ADVANCE, 0.05f);
    }
    card = find_card_by_title(content, "Max accel (mm/s^2)");
    PS_CHECK(card != NULL);
    if (card) {
        test_ui_click_label_button(card, "-");
        check_tune_limit(&capture, 3, PS_TUNE_ACCELERATION, 4900.0f);
        test_ui_click_label_button(card, "+");
        check_tune_limit(&capture, 4, PS_TUNE_ACCELERATION, 5100.0f);
    }
    card = find_card_by_title(content, "Max velocity (mm/s)");
    PS_CHECK(card != NULL);
    if (card) {
        test_ui_click_label_button(card, "-");
        check_tune_limit(&capture, 5, PS_TUNE_VELOCITY, 290.0f);
        test_ui_click_label_button(card, "+");
        check_tune_limit(&capture, 6, PS_TUNE_VELOCITY, 310.0f);
    }
    lv_obj_t *speed = find_card_by_title(content, "Speed factor");
    PS_CHECK(control_disabled(speed, "+"));
    model.snap.state = PS_PRINT_PRINTING;
    model.snap.pressure_advance_valid = false;
    ps_ui_set_model(&model);
    PS_CHECK(speed && !control_disabled(speed, "+"));
    test_ui_click_label_button(speed, "+");
    PS_CHECK(capture.commands.calls == 7 && capture.last.kind == PS_INTENT_TUNE_SPEED);
    lv_obj_t *pa = find_card_by_title(content, "Pressure advance");
    PS_CHECK(control_disabled(pa, "+"));
    test_ui_click_label_button(pa, "+");
    PS_CHECK(capture.commands.calls == 7);
    lv_obj_update_layout(content);
    lv_refr_now(NULL);
    test_ui_dump_ppm("console-tune-telemetry-unavailable", w, h);
    model.snap.max_accel_valid = false;
    model.snap.max_velocity_valid = false;
    ps_ui_set_model(&model);
    lv_obj_t *accel = find_card_by_title(content, "Max accel (mm/s^2)");
    PS_CHECK(accel != NULL);
    if (accel) {
        PS_CHECK(control_disabled(accel, "+"));
        PS_CHECK(control_disabled(accel, "-"));
        test_ui_click_label_button(accel, "+");
        test_ui_click_label_button(accel, "-");
    }
    lv_obj_t *velocity = find_card_by_title(content, "Max velocity (mm/s)");
    PS_CHECK(velocity != NULL);
    if (velocity) {
        PS_CHECK(control_disabled(velocity, "+"));
        PS_CHECK(control_disabled(velocity, "-"));
        test_ui_click_label_button(velocity, "+");
        test_ui_click_label_button(velocity, "-");
    }
    PS_CHECK(capture.commands.calls == 7);
    model.snap.max_accel_valid = true;
    model.snap.max_velocity_valid = true;
    model.snap.state = PS_PRINT_STANDBY;
    ps_ui_set_model(&model);
    test_ui_click_label_button(content, "Calibrate");
    test_ui_click_label_button(content, "PID / MPC & Level");
    lv_obj_update_layout(content);
    check_segment_selected(content, "PID / MPC & Level", "PID / MPC & Level");
    check_active_pane_opaque(content, "PID / MPC & Level", "Kalico MPC filament feedforward");
    lv_refr_now(NULL);
    test_ui_dump_ppm("console-pid-mpc", w, h);
    card = find_card_by_title(content, "Kalico MPC filament feedforward");
    PS_CHECK(card != NULL);
    if (card) {
        test_ui_click_label_button(card, "PETG (2.20)");
        PS_CHECK(capture.commands.calls == 8);
        PS_CHECK(strcmp(capture.commands.text,
                        "MPC_SET HEATER=extruder FILAMENT_HEAT_CAPACITY=2.20") == 0);
    }

    model.mpc_fan_breakpoints = 3;
    model.mpc_ambient_sensor = true;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    test_ui_click_label_button(content, "Calibrate");
    test_ui_click_label_button(content, "PID / MPC & Level");
    lv_obj_update_layout(content);
    card = find_card_by_title(content, "Kalico MPC filament feedforward");
    PS_CHECK(card != NULL);
    if (card) {
        test_ui_click_label_button(card, "PETG (2.20)");
        PS_CHECK(capture.commands.calls == 9);
        PS_CHECK(strcmp(capture.commands.text,
                        "MPC_SET HEATER=extruder FILAMENT_HEAT_CAPACITY=2.20 FAN_BREAKPOINTS=3 "
                        "AMBIENT_SENSOR=1") == 0);
    }

    model.firmware = PS_FIRMWARE_KLIPPER;
    model.caps.flags &= ~(uint32_t)PS_CAP_MPC;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Kalico MPC filament feedforward",
                                     false) == NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "PID & Level", false) != NULL);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
}

static unsigned mesh_timer_count(void) {
    unsigned count = 0;
    for (lv_timer_t *timer = lv_timer_get_next(NULL); timer; timer = lv_timer_get_next(timer))
        count++;
    return count;
}

static void check_mesh_refresh_cancel(void) {
    lv_obj_t *parent = lv_obj_create(lv_screen_active());
    unsigned base = mesh_timer_count();
    lv_obj_t *first = ps_console_mesh_pane(parent, ps_ui_ctx_get());
    ps_ui_model *model = (ps_ui_model *)ps_ui_model_get();
    int32_t sequence = lv_subject_get_int(ps_subj_mesh_seq);
    unsigned timers = mesh_timer_count();
    unsigned pane_timers = timers - base;
    bool valid = model->snap.mesh_valid;
    PS_CHECK(valid);
    model->snap.mesh_valid = false;
    lv_subject_set_int(ps_subj_mesh_seq, ++sequence);
    PS_CHECK(mesh_timer_count() == timers + 1);
    lv_obj_t *second = ps_console_mesh_pane(parent, ps_ui_ctx_get());
    PS_CHECK(mesh_timer_count() == timers + pane_timers);
    lv_obj_delete(first);
    model->snap.mesh_valid = valid;
    lv_subject_set_int(ps_subj_mesh_seq, ++sequence);
    PS_CHECK(mesh_timer_count() == timers + 1);
    lv_obj_delete(second);
    PS_CHECK(mesh_timer_count() == base);
    lv_obj_delete(parent);
}

void check_m17_mesh(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model empty;
    gcode_capture capture = {0};
    lv_obj_t *content;
    test_ui_fill_live(&model, false, true);
    model.animations = false;
    model.control_enabled = true;
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(2);
    lv_obj_clean(lv_layer_top());
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &capture);
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    test_ui_click_label_button(ps_shell_content(), "Bed Mesh");
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m17-mesh", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_mesh_profile), "default") == 0);
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "default", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Moonraker bed mesh", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "No probed mesh yet", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "Load", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Clear", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Probe", false) != NULL);

    test_ui_click_label_button(content, "Load");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(capture.text, "BED_MESH_PROFILE LOAD=\"default\"") == 0);
    test_ui_click_label_button(content, "Clear");
    PS_CHECK(capture.calls == 2);
    PS_CHECK(capture.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(capture.text, "BED_MESH_CLEAR") == 0);
    test_ui_click_label_button(content, "Probe");
    PS_CHECK(capture.calls == 2);
    test_ui_click_label_button(ps_ui_layer(), "Confirm");
    PS_CHECK(capture.calls == 3 && capture.kind == PS_INTENT_BED_MESH_CALIBRATE);

    lv_obj_t *input = test_ui_find_textarea(content);
    PS_CHECK(input != NULL);
    if (input) {
        lv_textarea_set_text(input, "saved mesh");
        test_ui_click_label_button(content, "Save profile");
        PS_CHECK(capture.calls == 3);
        test_ui_click_label_button(ps_ui_layer(), "Save profile");
        PS_CHECK(capture.calls == 4 && capture.kind == PS_INTENT_GCODE);
        PS_CHECK(strcmp(capture.text, "BED_MESH_PROFILE SAVE=\"saved mesh\"") == 0);

        static const char *const invalid[] = {"", "profile;name", "profile#name", "profile\"name"};
        for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
            lv_textarea_set_text(input, invalid[i]);
            test_ui_click_label_button(content, "Load");
            PS_CHECK(capture.calls == 4);
        }
        PS_CHECK(test_ui_find_label_text(ps_ui_layer(), "Invalid mesh profile name", false) !=
                 NULL);
        lv_obj_update_layout(content);
        check_segment_selected(content, "Input Shaper", "Bed Mesh");
        check_active_pane_opaque(content, "Input Shaper", "Moonraker bed mesh");
        lv_refr_now(NULL);
        test_ui_dump_ppm("console-mesh-profile-error", w, h);
    }

    empty = model;
    empty.snap.mesh_valid = false;
    empty.snap.mesh_rows = 0;
    empty.snap.mesh_cols = 0;
    empty.snap.mesh_profile[0] = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &empty);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m17-mesh-empty", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_mesh_profile), "None") == 0);
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "No probed mesh yet", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "None", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Load", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Clear", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Probe", false) != NULL);

    PS_CHECK(control_disabled(content, "Clear"));
    PS_CHECK(control_disabled(content, "Save profile"));
    input = test_ui_find_textarea(content);
    if (input) {
        lv_textarea_set_text(input, "saved mesh");
        test_ui_click_label_button(content, "Load");
        PS_CHECK(capture.calls == 5 && capture.kind == PS_INTENT_GCODE);
        PS_CHECK(strcmp(capture.text, "BED_MESH_PROFILE LOAD=\"saved mesh\"") == 0);
    }

    ps_ui_set_model(&model);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    ps_ui_refresh_screen();
    check_mesh_refresh_cancel();
    lv_obj_clean(lv_layer_top());
}
