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

void check_m17_tune(int32_t w, int32_t h) {
    ps_ui_model model;
    gcode_capture capture = {0};
    lv_obj_t *content;
    lv_obj_t *card;
    test_ui_fill_live(&model, false, true);
    model.firmware = PS_FIRMWARE_KALICO;
    model.caps.flags |= PS_CAP_MPC;
    model.snap.pressure_advance_valid = true;
    model.snap.pressure_advance = 0.04f;
    model.snap.max_accel_valid = true;
    model.snap.max_accel = 5000.0f;
    model.snap.max_velocity_valid = true;
    model.snap.max_velocity = 300.0f;
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(1);
    lv_obj_clean(lv_layer_top());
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

    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &capture);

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
        PS_CHECK(capture.calls == 1);
        PS_CHECK(strcmp(capture.text, "SET_PRESSURE_ADVANCE ADVANCE=0.03") == 0);
        test_ui_click_label_button(card, "+");
        PS_CHECK(capture.calls == 2);
        PS_CHECK(strcmp(capture.text, "SET_PRESSURE_ADVANCE ADVANCE=0.05") == 0);
    }
    card = find_card_by_title(content, "Max accel (mm/s^2)");
    PS_CHECK(card != NULL);
    if (card) {
        test_ui_click_label_button(card, "-");
        PS_CHECK(capture.calls == 3);
        PS_CHECK(strcmp(capture.text, "SET_VELOCITY_LIMIT ACCEL=4900") == 0);
        test_ui_click_label_button(card, "+");
        PS_CHECK(capture.calls == 4);
        PS_CHECK(strcmp(capture.text, "SET_VELOCITY_LIMIT ACCEL=5100") == 0);
    }
    card = find_card_by_title(content, "Max velocity (mm/s)");
    PS_CHECK(card != NULL);
    if (card) {
        test_ui_click_label_button(card, "-");
        PS_CHECK(capture.calls == 5);
        PS_CHECK(strcmp(capture.text, "SET_VELOCITY_LIMIT VELOCITY=290.0") == 0);
        test_ui_click_label_button(card, "+");
        PS_CHECK(capture.calls == 6);
        PS_CHECK(strcmp(capture.text, "SET_VELOCITY_LIMIT VELOCITY=310.0") == 0);
    }
    test_ui_click_label_button(content, "Calibrate");
    test_ui_click_label_button(content, "PID / MPC & Level");
    lv_obj_update_layout(content);
    lv_refr_now(NULL);
    test_ui_dump_ppm("console-pid-mpc", w, h);
    card = find_card_by_title(content, "Kalico MPC filament feedforward");
    PS_CHECK(card != NULL);
    if (card) {
        test_ui_click_label_button(card, "PETG (2.20)");
        PS_CHECK(capture.calls == 7);
        PS_CHECK(strcmp(capture.text, "MPC_SET HEATER=extruder FILAMENT_HEAT_CAPACITY=2.20") == 0);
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
    lv_obj_t *first = ps_console_mesh_pane(parent, ps_ui_ctx_get());
    ps_ui_model *model = (ps_ui_model *)ps_ui_model_get();
    int32_t sequence = lv_subject_get_int(ps_subj_mesh_seq);
    unsigned timers = mesh_timer_count();
    bool valid = model->snap.mesh_valid;
    PS_CHECK(valid);
    model->snap.mesh_valid = false;
    lv_subject_set_int(ps_subj_mesh_seq, ++sequence);
    PS_CHECK(mesh_timer_count() == timers + 1);
    lv_obj_t *second = ps_console_mesh_pane(parent, ps_ui_ctx_get());
    PS_CHECK(mesh_timer_count() == timers);
    lv_obj_delete(first);
    model->snap.mesh_valid = valid;
    lv_subject_set_int(ps_subj_mesh_seq, ++sequence);
    PS_CHECK(mesh_timer_count() == timers + 1);
    lv_obj_delete(second);
    PS_CHECK(mesh_timer_count() == timers);
    lv_obj_delete(parent);
}

void check_m17_mesh(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model empty;
    gcode_capture capture = {0};
    lv_obj_t *content;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(2);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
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

    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &capture);
    test_ui_click_label_button(content, "Load");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(capture.text, "BED_MESH_PROFILE LOAD=\"default\"") == 0);
    test_ui_click_label_button(content, "Clear");
    PS_CHECK(capture.calls == 2);
    PS_CHECK(capture.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(capture.text, "BED_MESH_CLEAR") == 0);
    {
        lv_mem_monitor_t mon;
        lv_mem_monitor(&mon);
        fprintf(stderr, "MEM mesh before probe used=%u total=%u max=%u frag=%u\n",
                (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.total_size,
                (unsigned)mon.max_used, (unsigned)mon.frag_pct);
    }
    test_ui_click_label_button(content, "Probe");
    test_ui_click_label_button(ps_ui_layer(), "Confirm");
    PS_CHECK(capture.calls == 3);
    PS_CHECK(capture.kind == PS_INTENT_BED_MESH_CALIBRATE);

    ps_ui_model *live = (ps_ui_model *)ps_ui_model_get();
    static const char invalid[] = {'"', '\r', '\n', 127};
    for (size_t i = 0; i < sizeof(invalid); i++) {
        snprintf(live->snap.mesh_profile, sizeof(live->snap.mesh_profile), "profile%cname",
                 invalid[i]);
        test_ui_click_label_button(ps_shell_content(), "Load");
        PS_CHECK(capture.calls == 3);
        lv_obj_clean(lv_layer_top());
    }
    memset(live->snap.mesh_profile, 'x', sizeof(live->snap.mesh_profile));
    test_ui_click_label_button(ps_shell_content(), "Load");
    PS_CHECK(capture.calls == 3);
    memcpy(live->snap.mesh_profile, model.snap.mesh_profile, sizeof(live->snap.mesh_profile));

    empty = model;
    empty.snap.mesh_valid = false;
    empty.snap.mesh_rows = 0;
    empty.snap.mesh_cols = 0;
    lv_obj_clean(lv_layer_top());
    fprintf(stderr, "mesh empty build\n");
    ps_ui_build(lv_screen_active(), &empty);
    fprintf(stderr, "mesh empty build done\n");
    ps_ui_show_screen(PS_SCREEN_ID_console);
    fprintf(stderr, "mesh empty show done\n");
    lv_obj_update_layout(ps_shell_content());
    fprintf(stderr, "mesh empty layout\n");
    lv_refr_now(lv_display_get_default());
    fprintf(stderr, "mesh empty refr\n");
    test_ui_dump_ppm("m17-mesh-empty", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_mesh_profile), "None") == 0);
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "No probed mesh yet", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "None", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Load", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Clear", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Probe", false) != NULL);

    ps_ui_set_model(&model);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    ps_ui_refresh_screen();
    check_mesh_refresh_cancel();
    lv_obj_clean(lv_layer_top());
}
