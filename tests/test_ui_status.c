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

void check_status_banner(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    lv_obj_t *content = ps_shell_content();
    lv_obj_t *status = lv_obj_get_child(content, 0);
    lv_obj_t *transient = lv_obj_get_child(content, 1);
    PS_CHECK(status != NULL && transient != NULL);
    if (!status || !transient)
        return;
    PS_CHECK(lv_obj_is_hidden(status));
    PS_CHECK(strcmp(lv_label_get_text(status), "") == 0);
    ps_shell_banner("Transient", true);
    PS_CHECK(!lv_obj_is_hidden(transient));
    ps_shell_banner(NULL, false);
    PS_CHECK(lv_obj_is_hidden(transient));

    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_set_model(&model);
    PS_CHECK(!lv_obj_is_hidden(status));
    PS_CHECK(strncmp(lv_label_get_text(status), "Moonraker disconnected",
                     strlen("Moonraker disconnected")) == 0);
    ps_shell_banner("Transient", true);
    PS_CHECK(!lv_obj_is_hidden(status));
    PS_CHECK(strncmp(lv_label_get_text(status), "Moonraker disconnected",
                     strlen("Moonraker disconnected")) == 0);
    ps_shell_banner("", false);
    PS_CHECK(!lv_obj_is_hidden(status));

    model.link_state = PS_LINK_STALE;
    ps_ui_set_model(&model);
    PS_CHECK(strncmp(lv_label_get_text(status), "Moonraker connection stale",
                     strlen("Moonraker connection stale")) == 0);
    model.link_state = PS_LINK_CONNECTING;
    ps_ui_set_model(&model);
    PS_CHECK(strncmp(lv_label_get_text(status), "Moonraker disconnected",
                     strlen("Moonraker disconnected")) == 0);
    model.link_state = PS_LINK_LIVE;
    ps_ui_set_model(&model);
    PS_CHECK(lv_obj_is_hidden(status));

    model.klippy_shutdown = true;
    ps_ui_set_model(&model);
    PS_CHECK(!lv_obj_is_hidden(status));
    PS_CHECK(strncmp(lv_label_get_text(status), "Klipper shutdown", strlen("Klipper shutdown")) ==
             0);
    PS_CHECK(ps_overlays_fault_active());
    lv_obj_clean(lv_layer_top());
    PS_CHECK(!ps_overlays_fault_active());
}

typedef struct estop_intent_capture {
    int calls;
    ps_intent_kind kind;
} estop_intent_capture;

static ps_err_t sink_capture_estop(const ps_command_intent *intent, void *user_data) {
    estop_intent_capture *capture = user_data;
    if (!capture)
        return PS_OK;
    capture->calls++;
    capture->kind = intent ? intent->kind : PS_INTENT_NONE;
    return PS_OK;
}

void check_estop_offline_modal(void) {
    ps_ui_model model;
    estop_intent_capture capture = {0};
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    model.estop_mode = PS_ESTOP_HARD;
    model.link_state = PS_LINK_DISCONNECTED;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    lv_obj_update_layout(ps_shell_content());

    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_estop, &capture);
    lv_obj_t *label = test_ui_find_label_text(lv_screen_active(), "E-STOP", false);
    PS_CHECK(label != NULL);
    if (label) {
        lv_obj_t *button = lv_obj_get_parent(label);
        lv_obj_t *glyph = lv_obj_get_child(button, 0);
        lv_area_t bounds;
        lv_obj_update_layout(lv_screen_active());
        lv_obj_get_coords(glyph, &bounds);
        lv_point_t center = {(bounds.x1 + bounds.x2) / 2, (bounds.y1 + bounds.y2) / 2};
        lv_obj_t *target = lv_indev_search_obj(button, &center);
        PS_CHECK(target == button);
        if (target)
            lv_obj_send_event(target, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "E-STOP Not Sent", false) != NULL);
    lv_obj_t *body = test_ui_find_label_text(layer, "Printer offline", true);
    PS_CHECK(body != NULL);
    if (body) {
        const char *text = lv_label_get_text(body);
        PS_CHECK(strstr(text, "E-STOP not sent") != NULL);
        PS_CHECK(strstr(text, "physical power switch") != NULL);
    }
    PS_CHECK(capture.calls == 0);
    PS_CHECK(!ps_overlays_fault_active());

    lv_obj_t *close = test_ui_find_label_text(layer, "Close", false);
    PS_CHECK(close != NULL);
    if (close)
        lv_obj_send_event(lv_obj_get_parent(close), LV_EVENT_CLICKED, NULL);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    model.link_state = PS_LINK_LIVE;
    ps_ui_set_model(&model);
    lv_obj_clean(lv_layer_top());
}

void check_concurrent_intent_confirms(void) {
    estop_intent_capture capture = {0};
    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_sink(sink_capture_estop, &capture);
    ps_ui_intent_set_control(true);
    PS_CHECK(ps_ui_intent_submit(ps_intent_print_start("test.gcode")) == PS_ERR_CONFIRM_REQUIRED);
    PS_CHECK(ps_ui_intent_submit(ps_intent_estop(PS_ESTOP_PROMPT)) == PS_ERR_CONFIRM_REQUIRED);
    PS_CHECK(lv_obj_get_child_count(layer) == 2);
    test_ui_click_label_button(lv_obj_get_child(layer, 0), "Confirm");
    PS_CHECK(capture.calls == 1 && capture.kind == PS_INTENT_PRINT_START);
    test_ui_click_label_button(layer, "Confirm");
    PS_CHECK(capture.calls == 2 && capture.kind == PS_INTENT_ESTOP);
    PS_CHECK(ps_ui_intent_submit(ps_intent_print_start("test.gcode")) == PS_ERR_CONFIRM_REQUIRED);
    ps_ui_intent_set_control(false);
    test_ui_click_label_button(layer, "Confirm");
    PS_CHECK(capture.calls == 2);
    lv_obj_clean(layer);
    ps_ui_intent_set_sink(NULL, NULL);
}

void check_wizard_estop_caption(void) {
    static const char caption[] = "Software UI - E-STOP does not replace a physical power switch.";
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    if (ps_wizard_active())
        ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    PS_CHECK(ps_wizard_open());
    lv_obj_t *layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    lv_obj_t *note = test_ui_find_label_text(layer, caption, false);
    PS_CHECK(note != NULL);
    if (note) {
        PS_CHECK(strcmp(lv_label_get_text(note), caption) == 0);
        PS_CHECK(lv_label_get_long_mode(note) == LV_LABEL_LONG_CLIP);
    }
    ps_wizard_close();
    PS_CHECK(!ps_wizard_active());
    lv_obj_clean(lv_layer_top());
}

void check_overlay_cleanup(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    ps_overlays_set_locked(true);
    ps_overlays_set_ambient(PS_AMBIENT_OVERLAY_AOD);
    ps_overlays_raise_fault("Test fault");
    PS_CHECK(ps_overlays_locked());
    PS_CHECK(ps_overlays_ambient_aod());
    PS_CHECK(ps_overlays_fault_active());
    lv_obj_clean(lv_layer_top());
    PS_CHECK(!ps_overlays_locked());
    PS_CHECK(!ps_overlays_ambient_aod());
    PS_CHECK(!ps_overlays_fault_active());
    ps_ui_build(lv_screen_active(), &model);
    lv_refr_now(lv_display_get_default());
    PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == 0);
}
