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

void check_extended_settings(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    setting_capture capture = {0};
    ps_ui_set_setting_observer(capture_setting, &capture);
    static const setting_case cases[] = {
        {PS_UI_SETTING_FONT, 9, 4},
        {PS_UI_SETTING_FONT, -1, 0},
        {PS_UI_SETTING_MOTION_SPEED, 10, 50},
        {PS_UI_SETTING_MOTION_SPEED, 300, 200},
        {PS_UI_SETTING_SLEEP_DURING_PRINT, 5, 1},
        {PS_UI_SETTING_AMBIENT_MODE, 9, 2},
        {PS_UI_SETTING_AMBIENT_BRIGHTNESS, 150, 100},
        {PS_UI_SETTING_AMBIENT_BRIGHTNESS, -1, 10},
        {PS_UI_SETTING_AMBIENT_CONTENT, 7, 1},
        {PS_UI_SETTING_AMBIENT_PIXEL_SHIFT, 4, 1},
        {PS_UI_SETTING_ESTOP_MODE, 9, 2},
        {PS_UI_SETTING_TOUCH_LOCK_HOLD_MS, 50, 100},
        {PS_UI_SETTING_TOUCH_LOCK_HOLD_MS, 9999, 5000},
        {PS_UI_SETTING_FAULT_ATTENTION, 9, 3},
        {PS_UI_SETTING_LOG_LEVEL, 9, 4},
        {PS_UI_SETTING_LANGUAGE, 9, 4},
        {PS_UI_SETTING_AUTO_RECONNECT, 4, 1},
        {PS_UI_SETTING_FIRST_RUN_COMPLETE, 5, 1},
        {PS_UI_SETTING_RETRY_DELAY, 0, 1},
        {PS_UI_SETTING_RETRY_DELAY, 999, 120},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ps_ui_notify_setting(cases[i].kind, cases[i].input);
        PS_CHECK(capture.calls == (int)i + 1);
        PS_CHECK(capture.kind == cases[i].kind && capture.value == cases[i].expected);
    }
    const ps_ui_model *m = ps_ui_model_get();
    PS_CHECK(m->font == 0);
    PS_CHECK(m->motion_speed == 200);
    PS_CHECK(m->sleep_during_print);
    PS_CHECK(m->ambient_mode == 2);
    PS_CHECK(m->ambient_brightness == 10);
    PS_CHECK(m->ambient_content == 1);
    PS_CHECK(m->ambient_pixel_shift);
    PS_CHECK(m->estop_mode == 2);
    PS_CHECK(m->touch_lock_hold_ms == 5000);
    PS_CHECK(m->fault_attention == 3);
    PS_CHECK(m->log_level == 4);
    PS_CHECK(m->language == 4);
    PS_CHECK(m->auto_reconnect);
    PS_CHECK(m->first_run_complete);
    PS_CHECK(m->network_timeout == 120);
    ps_ui_set_setting_observer(NULL, NULL);

    ps_ui_events_record("Unit test", "Event detail");
    ps_ui_notify_setting(PS_UI_SETTING_ACK_EVENTS, 0);
    {
        ps_ui_event events[PS_UI_EVENTS_MAX];
        size_t count = ps_ui_events_snapshot(events, PS_UI_EVENTS_MAX);
        PS_CHECK(count > 0 && events[0].acknowledged);
        PS_CHECK(strcmp(events[0].title, "Unit test") == 0);
    }
    ps_ui_notify_setting(PS_UI_SETTING_MARK_SERVICED, 0);
    PS_CHECK(ps_ui_model_get()->maint_carbon_h == 0);
    ps_ui_notify_setting(PS_UI_SETTING_MARK_SERVICED, 1);
    PS_CHECK(ps_ui_model_get()->maint_nozzle_h == 0);
    ps_ui_notify_setting(PS_UI_SETTING_MARK_SERVICED, 2);
    PS_CHECK(ps_ui_model_get()->maint_lube_h == 0);

    action_capture action = {0};
    PS_CHECK(!ps_ui_request_action(PS_UI_ACTION_OPEN_SETUP_WIZARD, 7));
    ps_ui_set_action_observer(capture_action, &action);
    PS_CHECK(ps_ui_request_action(PS_UI_ACTION_OPEN_SETUP_WIZARD, 7));
    PS_CHECK(action.calls == 1 && action.action == PS_UI_ACTION_OPEN_SETUP_WIZARD &&
             action.arg == 7);
    PS_CHECK(ps_ui_request_action(PS_UI_ACTION_RESET_SETTINGS, 0));
    PS_CHECK(action.calls == 2 && action.action == PS_UI_ACTION_RESET_SETTINGS && action.arg == 0);
    ps_ui_set_action_observer(NULL, NULL);
    PS_CHECK(!ps_ui_request_action(PS_UI_ACTION_RECONNECT, 0));
}
void check_dev_settings(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    setting_capture capture = {0};
    ps_ui_set_setting_observer(capture_setting, &capture);
#if PS_OEM_LOCK_DEV
    ps_ui_notify_setting(PS_UI_SETTING_DEV_MODE, 5);
    PS_CHECK(capture.calls == 0 && !ps_ui_model_get()->dev_mode);
#endif
    static const setting_case cases[] = {
#if !PS_OEM_LOCK_DEV
        {PS_UI_SETTING_DEV_MODE, 5, 1},
        {PS_UI_SETTING_DEV_MODE, 0, 0},
#endif
        {PS_UI_SETTING_PROFILE, 9, 3},
        {PS_UI_SETTING_PROFILE, 1, 1},
        {PS_UI_SETTING_SHOW_GRAPH, 0, 0},
        {PS_UI_SETTING_SHOW_GRAPH, 2, 1},
        {PS_UI_SETTING_OVERVIEW_MODE, 9, 3},
        {PS_UI_SETTING_OVERVIEW_MODE, 2, 2},
        {PS_UI_SETTING_GRAPH_HISTORY_PTS, 1, 10},
        {PS_UI_SETTING_GRAPH_HISTORY_PTS, 999, 600},
        {PS_UI_SETTING_GRAPH_HISTORY_PTS, 45, 45},
        {PS_UI_SETTING_THUMBNAILS, 0, 0},
        {PS_UI_SETTING_THUMBNAILS, 3, 1},
        {PS_UI_SETTING_ANIMATIONS, 0, 0},
        {PS_UI_SETTING_ANIMATIONS, 1, 1},
        {PS_UI_SETTING_POLL_RATE_HZ, 0, 1},
        {PS_UI_SETTING_POLL_RATE_HZ, 99, 30},
        {PS_UI_SETTING_POLL_RATE_HZ, 7, 7},
        {PS_UI_SETTING_CHANGED_ONLY, 0, 0},
        {PS_UI_SETTING_CHANGED_ONLY, 1, 1},
        {PS_UI_SETTING_CONSOLE_LIMIT, -5, 0},
        {PS_UI_SETTING_CONSOLE_LIMIT, 5000, 1000},
        {PS_UI_SETTING_CONSOLE_LIMIT, 250, 250},
        {PS_UI_SETTING_DEBUG_OVERLAY, 0, 0},
        {PS_UI_SETTING_DEBUG_OVERLAY, 2, 1},
        {PS_UI_SETTING_TOUCH_TARGETS, 0, 0},
        {PS_UI_SETTING_TOUCH_TARGETS, 1, 1},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ps_ui_notify_setting(cases[i].kind, cases[i].input);
        PS_CHECK(capture.calls == (int)i + 1);
        PS_CHECK(capture.kind == cases[i].kind && capture.value == cases[i].expected);
    }
    const ps_ui_model *m = ps_ui_model_get();
    PS_CHECK(!m->dev_mode);
    PS_CHECK(m->profile == 1);
    PS_CHECK(m->show_graph);
    PS_CHECK(m->overview_mode == 2);
    PS_CHECK(m->graph_history_pts == 45);
    PS_CHECK(m->thumbnails);
    PS_CHECK(m->animations);
    PS_CHECK(m->poll_rate_hz == 7);
    PS_CHECK(m->changed_only);
    PS_CHECK(m->console_limit == 250);
    PS_CHECK(m->debug_overlay);
    PS_CHECK(m->touch_targets);
    ps_ui_set_setting_observer(NULL, NULL);

#if !PS_OEM_LOCK_DEV
    ps_ui_show_screen(PS_SCREEN_ID_dev);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
#endif
}
