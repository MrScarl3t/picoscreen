/*
 * Purpose: Tests toast lifetime, hold interactions and style reuse.
 * Ownership: Each test creates and destroys its own display and widgets.
 * Threading: Single-threaded; uses the LVGL instance initialized by test_m3e.
 * Lifetime: No state retained beyond the test run.
 * Related: tests/test_m3e.c, tests/ps_test_util.h.
 */
#include "test_m3e_interactions.h"

#include <string.h>

#include "lvgl.h"
#include "ps_test_util.h"
#include "src/core/lv_obj_private.h"
#include "ui/widgets/ps_ui_widgets.h"

static void toast_deleted_cb(lv_event_t *e) {
    bool *deleted = lv_event_get_user_data(e);
    if (deleted)
        *deleted = true;
}

static void advance_ms(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i += 5) {
        lv_tick_inc(5);
        lv_timer_handler();
    }
}

static void toast_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)area;
    (void)px_map;
    lv_display_flush_ready(disp);
}

static void check_motion_paths(void) {
    for (int mode = PS_UI_M3_MOTION_OFF; mode <= PS_UI_M3_MOTION_EXPRESSIVE; ++mode) {
        ps_ui_m3_motion_set_mode((ps_ui_m3_motion_mode_t)mode);
        for (int kind = PS_UI_M3_SPRING_SPATIAL; kind <= PS_UI_M3_SPRING_EFFECTS; ++kind) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_values(&a, 83, -36);
            lv_anim_set_duration(&a, 240);
            lv_anim_path_cb_t path = ps_ui_m3_motion_path((ps_ui_m3_spring_kind_t)kind);
            int32_t previous = a.start_value;
            for (a.act_time = -3; a.act_time <= a.duration + 3; ++a.act_time) {
                int32_t value = path(&a);
                PS_CHECK(value <= previous && value >= a.end_value);
                if (a.act_time <= 0)
                    PS_CHECK(value == a.start_value);
                if (a.act_time >= a.duration)
                    PS_CHECK(value == a.end_value);
                previous = value;
            }
            a.duration = 0;
            a.act_time = 0;
            PS_CHECK(path(&a) == a.end_value);
        }
    }
}

typedef struct {
    lv_obj_t *delete_target;
    int hits;
} snackbar_action_test_t;

static void snackbar_action_cb(void *user_data) {
    snackbar_action_test_t *action = user_data;
    action->hits++;
    if (action->delete_target)
        lv_obj_delete(action->delete_target);
}

static void check_snackbar_alignment(lv_obj_t *layer, const char *message, bool two_lines,
                                     bool delete_in_action) {
    snackbar_action_test_t action = {0};
    bool deleted = false;
    lv_obj_t *bar = ps_ui_m3_snackbar_create(layer, message, 0, "OK", snackbar_action_cb, &action);
    PS_CHECK(bar != NULL);
    if (delete_in_action)
        action.delete_target = bar;
    lv_obj_add_event_cb(bar, toast_deleted_cb, LV_EVENT_DELETE, &deleted);
    lv_obj_t *row = lv_obj_get_child(bar, 0);
    lv_obj_t *label = lv_obj_get_child(row, 0);
    lv_obj_t *button = lv_obj_get_child(row, 1);
    lv_obj_t *action_label = lv_obj_get_child_by_type(button, 0, &lv_label_class);
    lv_obj_update_layout(bar);

    lv_area_t message_area, action_area, bar_area;
    lv_obj_get_coords(label, &message_area);
    lv_obj_get_coords(action_label, &action_area);
    lv_obj_get_coords(bar, &bar_area);
    int32_t center_delta = (message_area.y1 + message_area.y2) - (action_area.y1 + action_area.y2);
    PS_CHECK(center_delta >= -2 && center_delta <= 2);
    PS_CHECK(lv_obj_get_style_translate_y(action_label, 0) == 0);
    if (two_lines)
        PS_CHECK(lv_obj_get_height(label) > lv_obj_get_height(action_label));
    PS_CHECK(bar_area.x2 < 532);
    PS_CHECK(bar_area.y2 < 300);

    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    PS_CHECK(deleted);
    PS_CHECK(action.hits == 1);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
}

static void check_toast(void) {
    static uint8_t draw[532 * 10 * 2];
    lv_display_t *display = lv_display_create(532, 300);
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, toast_flush_cb);
    lv_obj_t *screen = lv_obj_create(NULL);
    PS_CHECK(screen != NULL);
    lv_screen_load(screen);

    lv_obj_t *layer = lv_layer_top();
    ps_ui_m3_motion_mode_t mode = ps_ui_m3_motion_mode();
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_OFF);
    ps_ui_m3_update();
    check_snackbar_alignment(layer, "Saved", false, false);
    check_snackbar_alignment(layer, "Settings saved\nReady to print", true, true);
    ps_ui_m3_motion_set_mode(mode);
    ps_ui_m3_update();
    const m3_context_t *ctx = ps_ui_m3_context();
    bool animated = ctx->motion != M3_REDUCED;
    lv_obj_t *toast = ps_ui_m3_toast_create(layer, "Saved", 80);
    PS_CHECK(toast != NULL);
    PS_CHECK(lv_obj_get_parent(toast) == layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(lv_obj_get_style_radius(toast, 0) == m3_dp(ctx->density, 4));
    PS_CHECK(lv_obj_get_style_border_width(toast, 0) == 0);
    PS_CHECK(lv_obj_get_style_opa(toast, 0) == LV_OPA_COVER);
    PS_CHECK(lv_obj_get_style_bg_opa(toast, 0) == LV_OPA_COVER);
    int32_t initial_y = lv_obj_get_style_translate_y(toast, 0);
    PS_CHECK(animated ? initial_y > 0 : initial_y == 0);
    bool deleted = false;
    lv_obj_add_event_cb(toast, toast_deleted_cb, LV_EVENT_DELETE, &deleted);
    advance_ms(55);
    PS_CHECK(!deleted);
    int32_t mid_y = lv_obj_get_style_translate_y(toast, 0);
    PS_CHECK(animated ? mid_y > 0 && mid_y < initial_y : mid_y == 0);
    lv_anim_delete_all();
    advance_ms(1000);
    PS_CHECK(deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    toast = ps_ui_m3_toast_create(layer, "Dismiss", 10);
    lv_obj_t *row = lv_obj_get_child(toast, 0);
    lv_obj_send_event(lv_obj_get_child(row, 1), LV_EVENT_CLICKED, NULL);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    lv_obj_t *parent = lv_obj_create(layer);
    toast = ps_ui_m3_toast_create(parent, "Pending", 10);
    deleted = false;
    lv_obj_add_event_cb(toast, toast_deleted_cb, LV_EVENT_DELETE, &deleted);
    lv_obj_delete(parent);
    PS_CHECK(deleted);
    advance_ms(500);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_display_delete(display);
}

static int s_hold_hits;
static int s_hold_clicks;
static void hold_done_cb(lv_event_t *e) {
    (void)e;
    s_hold_hits++;
}

static void hold_click_cb(lv_event_t *e) {
    (void)e;
    s_hold_clicks++;
}

static void check_hold(void) {
    static uint8_t draw[320 * 10 * 2];
    lv_display_t *display = lv_display_create(320, 240);
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_obj_t *screen = lv_obj_create(NULL);
    PS_CHECK(screen != NULL);
    lv_obj_t *button = ps_ui_m3_hold_button_create(screen, "Hold", hold_done_cb);
    PS_CHECK(button != NULL);
    lv_obj_add_event_cb(button, hold_click_cb, LV_EVENT_CLICKED, NULL);
    s_hold_hits = 0;
    s_hold_clicks = 0;
    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    lv_tick_inc(449);
    lv_obj_send_event(button, LV_EVENT_RELEASED, NULL);
    PS_CHECK(s_hold_hits == 0);
    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    lv_tick_inc(450);
    lv_obj_send_event(button, LV_EVENT_RELEASED, NULL);
    PS_CHECK(s_hold_hits == 1);
    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    PS_CHECK(s_hold_clicks == 0);
    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    lv_tick_inc(100);
    lv_obj_send_event(button, LV_EVENT_RELEASED, NULL);
    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    PS_CHECK(s_hold_hits == 1);
    PS_CHECK(s_hold_clicks == 1);
    lv_obj_delete(screen);
    lv_display_delete(display);
}

static void check_style_count(void) {
    lv_display_t *display = lv_display_create(320, 240);
    lv_obj_t *obj = lv_obj_create(lv_screen_active());
    ps_ui_m3_style_apply_bg(obj, PS_UI_M3_ROLE_SURFACE);
    ps_ui_m3_style_apply_text(obj, PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_m3_style_apply_outline(obj, PS_UI_M3_ROLE_OUTLINE);
    ps_ui_m3_style_apply_shape(obj, PS_UI_M3_SHAPE_MD);
    unsigned style_count = obj->style_cnt;
    for (unsigned tick = 0; tick < 100; tick++) {
        ps_ui_m3_style_apply_bg(obj, tick % 2 ? PS_UI_M3_ROLE_SURFACE : PS_UI_M3_ROLE_PRIMARY);
        ps_ui_m3_style_apply_fg(obj,
                                tick % 2 ? PS_UI_M3_ROLE_ON_SURFACE : PS_UI_M3_ROLE_ON_PRIMARY);
        ps_ui_m3_style_apply_outline(obj, PS_UI_M3_ROLE_OUTLINE);
        ps_ui_m3_style_apply_shape(obj, PS_UI_M3_SHAPE_MD);
        PS_CHECK(obj->style_cnt == style_count);
    }
    lv_display_delete(display);
}

void test_ps_ui_m3_interactions(void) {
    check_motion_paths();
    check_toast();
    check_hold();
    check_style_count();
}
