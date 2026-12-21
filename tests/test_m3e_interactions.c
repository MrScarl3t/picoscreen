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

static void check_toast(void) {
    static uint8_t draw[320 * 10 * 2];
    lv_display_t *display = lv_display_create(320, 240);
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, toast_flush_cb);
    lv_obj_t *screen = lv_obj_create(NULL);
    PS_CHECK(screen != NULL);
    lv_screen_load(screen);

    lv_obj_t *layer = lv_layer_top();
    lv_obj_t *toast = m3e_toast_create(layer, "Saved", 10);
    PS_CHECK(toast != NULL);
    PS_CHECK(lv_obj_get_parent(toast) == layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(lv_obj_get_style_pad_left(toast, LV_PART_MAIN) == 14);
    PS_CHECK(lv_obj_get_style_pad_right(toast, LV_PART_MAIN) == 14);
    PS_CHECK(lv_obj_get_style_pad_top(toast, LV_PART_MAIN) == 6);
    PS_CHECK(lv_obj_get_style_pad_bottom(toast, LV_PART_MAIN) == 6);
    lv_obj_t *label = lv_obj_get_child(toast, 1);
    PS_CHECK(label != NULL);
    PS_CHECK(lv_obj_get_style_text_font(label, LV_PART_MAIN) == &lv_font_montserrat_12);
    bool deleted = false;
    lv_obj_add_event_cb(toast, toast_deleted_cb, LV_EVENT_DELETE, &deleted);
    advance_ms(140);
    PS_CHECK(!deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_update_layout(layer);
    int32_t bottom = lv_obj_get_y(toast) + lv_obj_get_height(toast);
    PS_CHECK(lv_display_get_vertical_resolution(display) - bottom == 12);
    advance_ms(60);
    PS_CHECK(!deleted);
    advance_ms(300);
    PS_CHECK(deleted);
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
    const char *labels[] = {"1\xC2\xB0", "5\xC2\xB0", "10\xC2\xB0"};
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
    check_toast();
    check_hold();
    check_temp_stepper();
    check_style_count();
    check_mesh_projection();
}
