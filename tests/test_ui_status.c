/*
 * Purpose: Tests connection notices, E-STOP feedback, and overlay cleanup.
 * Ownership: Test harness owns the display and framebuffer.
 * Threading: Single-threaded; LVGL is initialised by the test runner.
 * Lifetime: Each test creates or rebuilds its UI before interaction.
 * Related: ui/ps_shell_banners.c, ui/ps_overlays.c, ui/ps_ui_intent.c.
 */
#include <string.h>

#include "lvgl.h"

#include "ps_test_util.h"
#include "ps_ui_test_harness.h"
#include "test_ui_internal.h"
#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_wizard.h"
#include "ui/widgets/ps_ui_widgets.h"

static const char waiting_text[] = "Waiting for Klipper";
static const char warning_text[] = "Klipper connection unavailable";

static lv_obj_t *connection_text(const char *text) {
    return test_ui_find_label_text(ps_ui_layer(), text, false);
}

static void advance_connection_clock(uint32_t ms) {
    lv_tick_inc(ms);
    lv_timer_handler();
}

static void expect_latest_event(const char *title, const char *detail) {
    ps_ui_event events[1];
    PS_CHECK(ps_ui_events_snapshot(events, 1) == 1);
    if (ps_ui_events_snapshot(events, 1) == 1) {
        PS_CHECK(strcmp(events[0].title, title) == 0);
        PS_CHECK(strcmp(events[0].detail, detail) == 0);
    }
}

void check_ui_event_transitions(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.link_state = PS_LINK_LIVE;
    model.link_stale = false;
    ps_ui_events_observe(&model);

    model.link_state = PS_LINK_DISCONNECTED;
    model.link_stale = false;
    ps_ui_events_observe(&model);
    expect_latest_event("Connection lost", "Moonraker link offline");

    model.link_state = PS_LINK_LIVE;
    ps_ui_events_observe(&model);
    model.link_state = PS_LINK_STALE;
    ps_ui_events_observe(&model);
    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_events_observe(&model);
    expect_latest_event("Connection lost", "Moonraker link offline");

    model.link_state = PS_LINK_LIVE;
    ps_ui_events_observe(&model);
    model.link_state = PS_LINK_CONNECTING;
    ps_ui_events_observe(&model);
    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_events_observe(&model);
    expect_latest_event("Connection failed", "Moonraker link offline");

    model.link_state = PS_LINK_DISCONNECTED;
    model.link_stale = true;
    ps_ui_events_observe(&model);
    model.link_stale = false;
    ps_ui_events_observe(&model);
    expect_latest_event("Link state", "Offline - disconnected");
}

void check_status_banner(void) {
    if (!display_create(532, 300)) {
        PS_CHECK(false);
        return;
    }
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    model.animations = false;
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
    PS_CHECK(!connection_text(waiting_text));
    ps_shell_banner("Transient", true);
    PS_CHECK(!lv_obj_is_hidden(transient));
    ps_shell_banner(NULL, false);
    PS_CHECK(lv_obj_is_hidden(transient));

    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_set_model(&model);
    PS_CHECK(lv_obj_is_hidden(status));
    lv_obj_t *waiting = connection_text(waiting_text);
    PS_CHECK(waiting != NULL);
    advance_connection_clock(10000);
    model.link_state = PS_LINK_CONNECTING;
    ps_ui_set_model(&model);
    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_set_model(&model);
    ps_ui_rebuild();
    status = lv_obj_get_child(ps_shell_content(), 0);
    PS_CHECK(lv_obj_is_hidden(status));
    PS_CHECK(connection_text(waiting_text) == waiting);
    advance_connection_clock(19999);
    PS_CHECK(connection_text(waiting_text) != NULL);
    PS_CHECK(!connection_text(warning_text));
    advance_connection_clock(1);
    PS_CHECK(!connection_text(waiting_text));
    lv_obj_t *warning = connection_text(warning_text);
    PS_CHECK(warning != NULL);
    PS_CHECK(lv_obj_is_hidden(status));
    if (warning) {
        lv_obj_t *bar = lv_obj_get_parent(warning);
        lv_obj_update_layout(bar);
        lv_area_t bounds;
        lv_obj_get_coords(bar, &bounds);
        PS_CHECK(bounds.x1 >= 0 && bounds.y1 >= 0 && bounds.x2 < 532 && bounds.y2 < 300);
        lv_obj_t *action = test_ui_find_label_text(bar, "Recovery", false);
        PS_CHECK(action != NULL);
        if (action) {
            lv_obj_get_coords(action, &bounds);
            lv_point_t center = {(bounds.x1 + bounds.x2) / 2, (bounds.y1 + bounds.y2) / 2};
            PS_CHECK(lv_indev_search_obj(lv_layer_top(), &center) == lv_obj_get_parent(action));
        }
    }
    advance_connection_clock(5999);
    PS_CHECK(connection_text(warning_text) != NULL);
    advance_connection_clock(1);
    PS_CHECK(!connection_text(warning_text));
    ps_ui_set_model(&model);
    advance_connection_clock(30000);
    PS_CHECK(!connection_text(waiting_text) && !connection_text(warning_text));

    model.link_state = PS_LINK_LIVE;
    ps_ui_set_model(&model);
    model.link_state = PS_LINK_STALE;
    ps_ui_set_model(&model);
    PS_CHECK(connection_text(waiting_text) != NULL);
    advance_connection_clock(29999);
    model.link_state = PS_LINK_LIVE;
    ps_ui_set_model(&model);
    PS_CHECK(!connection_text(waiting_text));
    advance_connection_clock(1);
    PS_CHECK(!connection_text(warning_text));

    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_set_model(&model);
    PS_CHECK(connection_text(waiting_text) != NULL);
    advance_connection_clock(29999);
    PS_CHECK(!connection_text(warning_text));
    advance_connection_clock(1);
    PS_CHECK(connection_text(warning_text) != NULL);
    test_ui_click_label_button(ps_ui_layer(), "Recovery");
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_RELIABILITY);
    PS_CHECK(!connection_text(warning_text));

    model.link_state = PS_LINK_LIVE;
    ps_ui_set_model(&model);
    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_set_model(&model);
    PS_CHECK(connection_text(waiting_text) != NULL);
    model.klippy_shutdown = true;
    ps_ui_set_model(&model);
    PS_CHECK(!lv_obj_is_hidden(status));
    PS_CHECK(strncmp(lv_label_get_text(status), "Klipper shutdown", strlen("Klipper shutdown")) ==
             0);
    PS_CHECK(ps_overlays_fault_active());
    PS_CHECK(!connection_text(waiting_text));
    advance_connection_clock(30000);
    PS_CHECK(!connection_text(warning_text));
    PS_CHECK(!lv_obj_is_hidden(status));
    lv_obj_clean(lv_layer_top());
    PS_CHECK(!ps_overlays_fault_active());

    model.klippy_shutdown = false;
    ps_ui_set_model(&model);
    PS_CHECK(lv_obj_is_hidden(status));
    PS_CHECK(connection_text(waiting_text) != NULL);
    lv_obj_clean(lv_layer_top());
    advance_connection_clock(30000);
    PS_CHECK(!connection_text(warning_text));
    model.link_state = PS_LINK_LIVE;
    ps_ui_set_model(&model);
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
        lv_area_t bounds;
        lv_obj_update_layout(lv_screen_active());
        lv_obj_get_coords(label, &bounds);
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
