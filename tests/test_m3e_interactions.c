/*
 * Purpose: Tests toast lifetime, hold interactions and temperature step controls.
 * Ownership: Each test creates and destroys its own display and widgets.
 * Threading: Single-threaded; uses the LVGL instance initialized by test_m3e.
 * Lifetime: No state retained beyond the test run.
 * Related: tests/test_m3e.c, tests/ps_test_util.h.
 */
#include "test_m3e_interactions.h"

#include <string.h>

#include "lvgl.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"
#include "ps_test_util.h"
#include "src/core/lv_obj_private.h"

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
    for (int mode = M3E_MOTION_OFF; mode <= M3E_MOTION_EXPRESSIVE; ++mode) {
        m3e_motion_set_mode((m3e_motion_mode_t)mode);
        for (int kind = M3E_SPRING_SPATIAL; kind <= M3E_SPRING_EFFECTS; ++kind) {
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_values(&a, 83, -36);
            lv_anim_set_duration(&a, 240);
            lv_anim_path_cb_t path = m3e_motion_path((m3e_spring_kind_t)kind);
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

static void snackbar_action_cb(void *user_data) {
    int *hits = user_data;
    ++*hits;
}

static void check_snackbar_alignment(lv_obj_t *layer, const char *message, bool two_lines) {
    int hits = 0;
    bool deleted = false;
    lv_obj_t *bar = m3e_snackbar_create(layer, message, 0, "OK", snackbar_action_cb, &hits);
    PS_CHECK(bar != NULL);
    lv_obj_add_event_cb(bar, toast_deleted_cb, LV_EVENT_DELETE, &deleted);
    lv_obj_t *label = lv_obj_get_child(bar, 0);
    lv_obj_t *button = lv_obj_get_child(bar, 1);
    lv_obj_t *action_label = lv_obj_get_child(button, 0);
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
    PS_CHECK(hits == 1);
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
    m3e_motion_mode_t mode = m3e_motion_mode();
    m3e_motion_set_mode(M3E_MOTION_OFF);
    check_snackbar_alignment(layer, "Saved", false);
    check_snackbar_alignment(layer, "Settings saved\nReady to print", true);
    m3e_motion_set_mode(mode);
    lv_obj_t *toast = m3e_toast_create(layer, "Saved", 10);
    PS_CHECK(toast != NULL);
    PS_CHECK(lv_obj_get_parent(toast) == layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(lv_obj_get_style_radius(toast, 0) == m3e_scale_px(10));
    PS_CHECK(lv_obj_get_style_border_width(toast, 0) == 0);
    PS_CHECK(lv_obj_get_style_opa(toast, 0) == LV_OPA_COVER);
    PS_CHECK(lv_obj_get_style_bg_opa(toast, 0) == LV_OPA_COVER);
    int32_t initial_y = lv_obj_get_style_translate_y(toast, 0);
    PS_CHECK(initial_y > 0);
    bool deleted = false;
    lv_obj_add_event_cb(toast, toast_deleted_cb, LV_EVENT_DELETE, &deleted);
    advance_ms(55);
    int32_t mid_y = lv_obj_get_style_translate_y(toast, 0);
    PS_CHECK(mid_y > 0 && mid_y < initial_y);
    advance_ms(185);
    PS_CHECK(!deleted);
    PS_CHECK(lv_obj_get_style_translate_y(toast, 0) == 0);
    advance_ms(30);
    PS_CHECK(!deleted);
    lv_anim_delete_all();
    advance_ms(200);
    PS_CHECK(deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    toast = m3e_toast_create(layer, "Dismiss", 10);
    lv_obj_send_event(lv_obj_get_child(toast, 1), LV_EVENT_CLICKED, NULL);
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
    lv_obj_t *button = m3e_hold_button_create(screen, "Hold", hold_done_cb);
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

static lv_obj_t *find_temp_control(lv_obj_t *obj, const char *text) {
    if (lv_obj_check_type(obj, &lv_label_class) && strcmp(lv_label_get_text(obj), text) == 0)
        return lv_obj_get_parent(obj);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *match = find_temp_control(lv_obj_get_child(obj, (int32_t)i), text);
        if (match)
            return match;
    }
    return NULL;
}

static void temp_applied(float value, void *data) {
    (void)value;
    (*(int *)data)++;
}

static void temp_advance(void) {
    lv_tick_inc(85);
    lv_timer_handler();
}

static void check_temp_stepper(void) {
    static uint8_t draw[320 * 10 * 2];
    lv_display_t *display = lv_display_create(320, 240);
    PS_CHECK(display != NULL);
    if (!display)
        return;
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, toast_flush_cb);
    lv_obj_t *screen = lv_display_get_screen_active(display);
    int calls = 0;
    lv_obj_t *dialog = m3e_temp_dialog_create(screen, "Temperature", 100, temp_applied, &calls);
    lv_obj_t *buttons[] = {find_temp_control(dialog, "-"), find_temp_control(dialog, "+")};
    lv_obj_t *cancel = find_temp_control(dialog, "Cancel");
    const int steps[] = {1, 5, 10};
    const char *labels[] = {"1 \xC2\xB0", "5 \xC2\xB0", "10 \xC2\xB0"};
    PS_CHECK(buttons[0] && buttons[1] && cancel);
    if (!buttons[0] || !buttons[1] || !cancel) {
        lv_display_delete(display);
        return;
    }

    for (size_t j = 0; j < sizeof(steps) / sizeof(steps[0]); j++) {
        lv_obj_t *step = find_temp_control(dialog, labels[j]);
        PS_CHECK(step != NULL);
        if (!step)
            continue;
        lv_obj_send_event(step, LV_EVENT_CLICKED, NULL);
        for (int k = 0; k < 2; k++) {
            int delta = k == 0 ? -steps[j] : steps[j];
            m3e_temp_dialog_set_value(dialog, 100);
            lv_obj_send_event(buttons[k], LV_EVENT_PRESSED, NULL);
            PS_CHECK(m3e_temp_dialog_get_value(dialog) == 100 + delta);
            lv_obj_send_event(buttons[k], LV_EVENT_RELEASED, NULL);
            temp_advance();
            PS_CHECK(m3e_temp_dialog_get_value(dialog) == 100 + delta);

            lv_obj_send_event(buttons[k], LV_EVENT_PRESSED, NULL);
            PS_CHECK(m3e_temp_dialog_get_value(dialog) == 100 + 2 * delta);
            temp_advance();
            PS_CHECK(m3e_temp_dialog_get_value(dialog) == 100 + 3 * delta);
            temp_advance();
            PS_CHECK(m3e_temp_dialog_get_value(dialog) == 100 + 4 * delta);
            lv_obj_send_event(buttons[k], LV_EVENT_PRESS_LOST, NULL);
            temp_advance();
            PS_CHECK(m3e_temp_dialog_get_value(dialog) == 100 + 4 * delta);
        }
    }

    for (int k = 0; k < 2; k++) {
        int bound = k == 0 ? 0 : 300;
        m3e_temp_dialog_set_value(dialog, k == 0 ? 1 : 299);
        lv_obj_send_event(buttons[k], LV_EVENT_PRESSED, NULL);
        PS_CHECK(m3e_temp_dialog_get_value(dialog) == bound);
        temp_advance();
        PS_CHECK(m3e_temp_dialog_get_value(dialog) == bound);
    }
    lv_obj_send_event(cancel, LV_EVENT_CLICKED, NULL);
    PS_CHECK(lv_obj_get_child_count(screen) == 0);
    temp_advance();
    PS_CHECK(calls == 0);
    lv_display_delete(display);
}

static void check_style_count(void) {
    lv_display_t *display = lv_display_create(320, 240);
    lv_obj_t *obj = lv_obj_create(lv_screen_active());
    m3e_style_apply_bg(obj, M3E_ROLE_SURFACE);
    m3e_style_apply_text(obj, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    m3e_style_apply_outline(obj, M3E_ROLE_OUTLINE);
    m3e_style_apply_shape(obj, M3E_SHAPE_MD);
    unsigned style_count = obj->style_cnt;
    for (unsigned tick = 0; tick < 100; tick++) {
        m3e_style_apply_bg(obj, tick % 2 ? M3E_ROLE_SURFACE : M3E_ROLE_PRIMARY);
        m3e_style_apply_fg(obj, tick % 2 ? M3E_ROLE_ON_SURFACE : M3E_ROLE_ON_PRIMARY);
        m3e_style_apply_outline(obj, M3E_ROLE_OUTLINE);
        m3e_style_apply_shape(obj, M3E_SHAPE_MD);
        PS_CHECK(obj->style_cnt == style_count);
    }
    lv_display_delete(display);
}

static void check_mesh_triangle(lv_event_t *event) {
    lv_draw_triangle_dsc_t *triangle = lv_draw_task_get_triangle_dsc(lv_event_get_param(event));
    if (!triangle)
        return;
    lv_point_precise_t *p = triangle->p;
    float cross = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[1].y - p[0].y) * (p[2].x - p[0].x);
    PS_CHECK(cross > 0);
    (*(unsigned *)lv_event_get_user_data(event))++;
}

static void check_mesh_projection(void) {
    static uint16_t draw[160 * 160];
    unsigned triangles = 0;
    lv_display_t *display = lv_display_create(160, 160);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(display, toast_flush_cb);
    lv_obj_t *mesh = m3e_mesh_create(lv_screen_active(), 2, 2);
    lv_obj_set_size(mesh, 150, 150);
    lv_obj_set_send_draw_task_events(mesh, true);
    lv_obj_add_event_cb(mesh, check_mesh_triangle, LV_EVENT_DRAW_TASK_ADDED, &triangles);
    m3e_mesh_set_point(mesh, 0, 0, -0.5f);
    m3e_mesh_set_point(mesh, 1, 0, 0.5f);
    m3e_mesh_set_point(mesh, 0, 1, -0.5f);
    m3e_mesh_set_point(mesh, 1, 1, 0.5f);
    lv_refr_now(display);
    PS_CHECK(triangles == 2);
    lv_display_delete(display);
}

void test_m3e_interactions(void) {
    check_motion_paths();
    check_toast();
    check_hold();
    check_temp_stepper();
    check_style_count();
    check_mesh_projection();
}
