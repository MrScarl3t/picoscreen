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

#include "ps_mock.h"
#include "ps_test_util.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_modal_temp_internal.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_wizard.h"

typedef struct size_case {
    int32_t w;
    int32_t h;
} size_case;

static uint16_t *s_fb;
/* Optional PPM dump for side-by-side visual review: PS_UI_RENDER_DIR=<dir>. */
static const char *s_render_dir;

static void dump_ppm(const char *tag, int32_t w, int32_t h) {
    if (!s_render_dir || !s_fb)
        return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s-%dx%d.ppm", s_render_dir, tag, (int)w, (int)h);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", (int)w, (int)h);
    for (int32_t y = 0; y < h; y++) {
        for (int32_t x = 0; x < w; x++) {
            uint16_t v = s_fb[(size_t)y * (size_t)w + (size_t)x];
            uint8_t rgb[3] = {(uint8_t)((v >> 11) << 3), (uint8_t)(((v >> 5) & 0x3F) << 2),
                              (uint8_t)((v & 0x1F) << 3)};
            fwrite(rgb, 1, sizeof(rgb), f);
        }
    }
    fclose(f);
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)area;
    (void)px_map;
    lv_display_flush_ready(disp);
}

static bool display_create(int32_t w, int32_t h) {
    lv_display_t *old = lv_display_get_default();
    if (old)
        lv_display_delete(old);
    free(s_fb);
    s_fb = malloc((size_t)w * (size_t)h * sizeof(uint16_t));
    if (!s_fb)
        return false;
    lv_display_t *disp = lv_display_create(w, h);
    lv_display_set_buffers(disp, s_fb, NULL, (uint32_t)((size_t)w * h * 2),
                           LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, flush_cb);
    return true;
}

static int distinct_colors(int32_t w, int32_t h) {
    uint16_t seen[8] = {0};
    int count = 0;
    for (int32_t y = 0; y < h; y += 13) {
        for (int32_t x = 0; x < w; x += 17) {
            uint16_t v = s_fb[(size_t)y * (size_t)w + (size_t)x];
            bool found = false;
            for (int i = 0; i < count; i++)
                found = found || seen[i] == v;
            if (!found && count < 8)
                seen[count++] = v;
        }
    }
    return count;
}

static void render_dev_view(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_mock_fill(&model, false, true);
    model.dev_mode = true;
    model.active_screen = PS_SCREEN_ID_dev;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_dev);
    lv_refr_now(lv_display_get_default());
    dump_ppm("dev", w, h);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_dev);
    PS_CHECK(distinct_colors(w, h) >= 3);
}

static void render_view(int32_t screen, bool printing, bool modal, m3e_mode_t theme,
                        const char *tag) {
    ps_ui_model model;
    ps_mock_fill(&model, printing, true);
    model.theme = theme;
    model.active_screen = screen;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(screen);
    if (modal)
        ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 215);
    lv_refr_now(lv_display_get_default());
    dump_ppm(tag, lv_display_get_horizontal_resolution(NULL),
             lv_display_get_vertical_resolution(NULL));
    PS_CHECK(distinct_colors(lv_display_get_horizontal_resolution(NULL),
                             lv_display_get_vertical_resolution(NULL)) >= 3);
}

static ps_err_t sink_result(const ps_command_intent *intent, void *user_data) {
    (void)intent;
    return *(const ps_err_t *)user_data;
}

static void toast_delete_cb(lv_event_t *e) {
    bool *deleted = lv_event_get_user_data(e);
    if (deleted)
        *deleted = true;
}

static const char *toast_text(lv_obj_t *toast) {
    lv_obj_t *label = toast ? lv_obj_get_child(toast, 1) : NULL;
    return label ? lv_label_get_text(label) : "";
}

static void advance_ms(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i += 10) {
        lv_tick_inc(10);
        lv_timer_handler();
    }
}

static void check_command_feedback_toast(void) {
    ps_ui_model model;
    ps_mock_fill(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    lv_obj_t *banner = lv_obj_get_child(ps_shell_content(), 0);
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(banner != NULL);
    PS_CHECK(layer == lv_layer_top());
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    ps_err_t result = PS_OK;
    ps_ui_intent_set_sink(sink_result, &result);

    PS_CHECK(ps_ui_intent_submit(ps_intent_home(PS_HOME_ALL)) == PS_OK);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *first = lv_obj_get_child(layer, 0);
    PS_CHECK(first != NULL);
    PS_CHECK(strcmp(toast_text(first), "Command sent to Moonraker") == 0);
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    bool first_deleted = false;
    lv_obj_add_event_cb(first, toast_delete_cb, LV_EVENT_DELETE, &first_deleted);
    result = PS_ERR_IO;
    PS_CHECK(ps_ui_intent_submit(ps_intent_home(PS_HOME_ALL)) == PS_ERR_IO);
    PS_CHECK(first_deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *second = lv_obj_get_child(layer, 0);
    PS_CHECK(second != NULL);
    PS_CHECK(strcmp(toast_text(second), "Not connected to Moonraker") == 0);
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    lv_obj_clean(layer);
    ps_toast(layer, "First notice");
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *first_plain = lv_obj_get_child(layer, 0);
    PS_CHECK(first_plain != NULL);
    PS_CHECK(strcmp(toast_text(first_plain), "First notice") == 0);
    bool plain_deleted = false;
    lv_obj_add_event_cb(first_plain, toast_delete_cb, LV_EVENT_DELETE, &plain_deleted);
    ps_toast(layer, "Second notice");
    PS_CHECK(plain_deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(strcmp(toast_text(lv_obj_get_child(layer, 0)), "Second notice") == 0);

    lv_obj_clean(layer);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

static void check_temp_apply_toast(void) {
    ps_ui_model model;
    ps_mock_fill(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    ps_err_t result = PS_OK;
    ps_ui_intent_set_sink(sink_result, &result);

    ps_modal_temp(layer, ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 205);
    PS_CHECK(ps_temp_open_dialog != NULL);
    temp_state *st = lv_obj_get_user_data(ps_temp_open_dialog);
    PS_CHECK(st != NULL && st->apply != NULL);
    lv_obj_send_event(st->apply, LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_temp_open_dialog == NULL);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *toast = lv_obj_get_child(layer, 0);
    PS_CHECK(toast != NULL);
    PS_CHECK(strcmp(toast_text(toast), "Command sent to Moonraker") == 0);

    bool deleted = false;
    lv_obj_add_event_cb(toast, toast_delete_cb, LV_EVENT_DELETE, &deleted);
    advance_ms(140);
    PS_CHECK(!deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    advance_ms(2800);
    PS_CHECK(deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

typedef struct setting_capture {
    int calls;
    ps_ui_setting_kind kind;
    int32_t value;
} setting_capture;

static void capture_setting(ps_ui_setting_kind kind, int32_t value, void *user) {
    setting_capture *capture = user;
    capture->calls++;
    capture->kind = kind;
    capture->value = value;
}

static void check_setting_observer(void) {
    ps_ui_model model;
    ps_mock_fill(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.rotation = 0;
    model.backlight = 80;
    model.auto_sleep = 600;
    model.motion_level = 1;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    setting_capture capture = {0};
    ps_ui_set_setting_observer(capture_setting, &capture);

    ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, 150);
    PS_CHECK(capture.calls == 1 && capture.kind == PS_UI_SETTING_BACKLIGHT && capture.value == 100);
    PS_CHECK(ps_ui_model_get()->backlight == 100);
    ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, -5);
    PS_CHECK(capture.calls == 2 && capture.value == 0);
    PS_CHECK(ps_ui_model_get()->backlight == 0);

    ps_ui_notify_setting(PS_UI_SETTING_AUTO_SLEEP, 9999);
    PS_CHECK(capture.calls == 3 && capture.kind == PS_UI_SETTING_AUTO_SLEEP &&
             capture.value == 3600);
    PS_CHECK(ps_ui_model_get()->auto_sleep == 3600);

    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, 7);
    PS_CHECK(capture.calls == 4 && capture.kind == PS_UI_SETTING_MOTION_LEVEL &&
             capture.value == 2);
    PS_CHECK(ps_ui_model_get()->motion_level == 2);
    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, 1);
    PS_CHECK(ps_ui_model_get()->motion_level == 1);

    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, 45);
    PS_CHECK(capture.calls == 5);
    PS_CHECK(ps_ui_model_get()->rotation == 0);
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, 90);
    PS_CHECK(capture.calls == 6 && capture.kind == PS_UI_SETTING_ROTATION && capture.value == 90);
    PS_CHECK(ps_ui_model_get()->rotation == 90);

    ps_ui_rebuild();
    lv_refr_now(lv_display_get_default());
    ps_ui_refresh_screen();
    lv_refr_now(lv_display_get_default());
    PS_CHECK(distinct_colors(lv_display_get_horizontal_resolution(NULL),
                             lv_display_get_vertical_resolution(NULL)) >= 3);
    ps_ui_set_setting_observer(NULL, NULL);
}

typedef struct setting_case {
    ps_ui_setting_kind kind;
    int32_t input;
    int32_t expected;
} setting_case;

typedef struct action_capture {
    int calls;
    ps_ui_action action;
    int32_t arg;
} action_capture;

static void capture_action(ps_ui_action action, int32_t arg, void *user) {
    action_capture *capture = user;
    capture->calls++;
    capture->action = action;
    capture->arg = arg;
}

static void check_extended_settings(void) {
    ps_ui_model model;
    ps_mock_fill(&model, false, true);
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

static size_t cfg_preview_test_text(char *out, size_t cap, void *user) {
    static const char text[] = "dev: false\n";
    size_t length = sizeof(text) - 1;
    size_t copy;
    (void)user;
    if (out == NULL || cap == 0) {
        return 0;
    }
    copy = length < cap ? length : cap;
    memcpy(out, text, copy);
    return length;
}

static size_t cfg_preview_test_fail(char *out, size_t cap, void *user) {
    (void)out;
    (void)cap;
    (void)user;
    return 0;
}

static void check_cfg_preview(void) {
    char out[64];
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
    ps_ui_set_cfg_preview_provider(cfg_preview_test_text, NULL);
    memset(out, 'x', sizeof(out));
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 11);
    PS_CHECK(strcmp(out, "dev: false\n") == 0);
    out[0] = 'x';
    PS_CHECK(ps_ui_cfg_preview(out, 4) == 0);
    PS_CHECK(out[0] == '\0');
    PS_CHECK(ps_ui_cfg_preview(NULL, sizeof(out)) == 0);
    ps_ui_set_cfg_preview_provider(cfg_preview_test_fail, NULL);
    out[0] = 'x';
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
    PS_CHECK(out[0] == '\0');
    ps_ui_set_cfg_preview_provider(NULL, NULL);
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
}

static void check_dev_settings(void) {
    ps_ui_model model;
    ps_mock_fill(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    setting_capture capture = {0};
    ps_ui_set_setting_observer(capture_setting, &capture);
    static const setting_case cases[] = {
        {PS_UI_SETTING_DEV_MODE, 5, 1},
        {PS_UI_SETTING_DEV_MODE, 0, 0},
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

    ps_ui_show_screen(PS_SCREEN_ID_dev);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
}

static void check_wizard_render(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_mock_fill(&model, false, true);
    model.active_screen = 0;
    if (ps_wizard_active())
        ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    PS_CHECK(!ps_wizard_active());
    PS_CHECK(ps_wizard_open());
    PS_CHECK(ps_wizard_active());
    PS_CHECK(ps_wizard_step() == 1);
    PS_CHECK(lv_obj_get_child_count(lv_layer_top()) > 0);
    for (int32_t step = 1; step <= 5; step++) {
        if (step > 1) {
            ps_wizard_show_step(step);
            PS_CHECK(ps_wizard_step() == step);
        }
        lv_refr_now(lv_display_get_default());
        char tag[32];
        snprintf(tag, sizeof(tag), "wizard-step%d", (int)step);
        dump_ppm(tag, w, h);
        PS_CHECK(distinct_colors(w, h) >= 3);
    }
    ps_wizard_close();
    PS_CHECK(!ps_wizard_active());
    PS_CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
}

int main(void) {
    static const size_case sizes[] = {
        {800, 480}, {532, 300}, {480, 320}, {480, 800}, {720, 720}, {1024, 600},
    };
    lv_init();
    s_render_dir = getenv("PS_UI_RENDER_DIR");
    ps_ui_init();
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        PS_CHECK(display_create(sizes[i].w, sizes[i].h));
        render_view(0, false, false, M3E_MODE_DARK, "home");
        render_view(0, false, true, M3E_MODE_DARK, "temp-modal");
        render_view(0, false, false, M3E_MODE_LIGHT, "home-light");
        render_view(PS_SCREEN_ID_print, false, false, M3E_MODE_DARK, "print-files");
        render_view(PS_SCREEN_ID_print, true, false, M3E_MODE_DARK, "print-active");
        render_view(PS_SCREEN_ID_console, false, false, M3E_MODE_DARK, "console");
        render_view(PS_SCREEN_ID_system, false, false, M3E_MODE_DARK, "system");
#if PS_TIER_ID >= 3
        render_view(PS_SCREEN_ID_spools, false, false, M3E_MODE_DARK, "spools");
#endif
        if ((sizes[i].w == 800 && sizes[i].h == 480) || (sizes[i].w == 532 && sizes[i].h == 300)) {
            check_wizard_render(sizes[i].w, sizes[i].h);
            render_dev_view(sizes[i].w, sizes[i].h);
        }
    }
    check_command_feedback_toast();
    check_temp_apply_toast();
    check_setting_observer();
    check_extended_settings();
    check_dev_settings();
    check_cfg_preview();
    free(s_fb);
    return ps_test_report("ui");
}
