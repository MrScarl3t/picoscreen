/*
 * Purpose: verifies m3e token contrast, spacing/radius scales, and motion policy mapping.
 * Ownership: test owns no persistent state; LVGL is initialised once for the run.
 * Threading: single-threaded; no display or indev is created.
 * Lifetime: static LVGL state lives for the process.
 * Related: libs/m3e/include/m3e/m3e_tokens.h, m3e_motion.h, tests/ps_test_util.h.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "lvgl.h"

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_motion.h"
#include "m3e/m3e_nav.h"
#include "m3e/m3e_overlay.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"
#include "ps_test_util.h"

static void check_mode(m3e_mode_t mode) {
    m3e_tokens_init(0x6750A4, mode);
    PS_CHECK(m3e_role_contrast(M3E_ROLE_ON_SURFACE, M3E_ROLE_SURFACE) >= 4.5);
    PS_CHECK(m3e_role_contrast(M3E_ROLE_ON_SURFACE_VARIANT, M3E_ROLE_SURFACE) >= 4.5);
    PS_CHECK(m3e_role_contrast(M3E_ROLE_OUTLINE, M3E_ROLE_SURFACE) >= 3.0);
    PS_CHECK(m3e_role_contrast(M3E_ROLE_ON_PRIMARY, M3E_ROLE_PRIMARY) >= 4.5);
    PS_CHECK(m3e_color_hex(M3E_ROLE_PRIMARY) != m3e_color_hex(M3E_ROLE_SURFACE));
    PS_CHECK(m3e_color_hex((m3e_role_t)M3E_ROLE_COUNT) == 0);
    PS_CHECK(m3e_color_hex((m3e_role_t)-1) == 0);
    /* Same seed and mode must retheme deterministically. */
    uint32_t first = m3e_color_hex(M3E_ROLE_PRIMARY);
    m3e_tokens_retheme(0x6750A4, mode);
    PS_CHECK(first == m3e_color_hex(M3E_ROLE_PRIMARY));
}

static bool style_font_is(m3e_text_role_t role, const lv_font_t *expected) {
    lv_style_value_t v;
    if (lv_style_get_prop(m3e_text_style(role), LV_STYLE_TEXT_FONT, &v) != LV_STYLE_RES_FOUND)
        return false;
    return v.ptr == expected;
}

static void check_scale(void) {
    PS_CHECK(m3e_tokens_scale_pct() == 100);
    PS_CHECK(m3e_scale_px(10) == 10);
    PS_CHECK(m3e_scale_px(-10) == -10);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_12) == &lv_font_montserrat_12);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_18) == &lv_font_montserrat_18);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_22) == &lv_font_montserrat_22);
    PS_CHECK(m3e_font_resolve(&lv_font_unscii_16) == &lv_font_unscii_16);
    PS_CHECK(style_font_is(M3E_TEXT_LABEL, &lv_font_montserrat_14));
    PS_CHECK(style_font_is(M3E_TEXT_BODY, &lv_font_montserrat_16));
    PS_CHECK(style_font_is(M3E_TEXT_TITLE, &lv_font_montserrat_20));
    PS_CHECK(style_font_is(M3E_TEXT_HEADLINE, &lv_font_montserrat_28));
    PS_CHECK(style_font_is(M3E_TEXT_MICRO, &lv_font_montserrat_10));
    PS_CHECK(style_font_is(M3E_TEXT_CAPTION, &lv_font_montserrat_12));

    m3e_tokens_set_scale_pct(120);
    PS_CHECK(m3e_tokens_scale_pct() == 120);
    PS_CHECK(m3e_scale_px(10) == 12);
    PS_CHECK(m3e_scale_px(-10) == -12);
    PS_CHECK(m3e_space(1) == 5);
    PS_CHECK(m3e_shape_radius(M3E_SHAPE_MD) == 14);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_10) == &lv_font_montserrat_12);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_12) == &lv_font_montserrat_14);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_14) == &lv_font_montserrat_16);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_16) == &lv_font_montserrat_20);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_20) == &lv_font_montserrat_24);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_24) == &lv_font_montserrat_28);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_28) == &lv_font_montserrat_34);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_36) == &lv_font_montserrat_36);
    PS_CHECK(style_font_is(M3E_TEXT_MICRO, &lv_font_montserrat_12));
    PS_CHECK(style_font_is(M3E_TEXT_CAPTION, &lv_font_montserrat_14));
    PS_CHECK(style_font_is(M3E_TEXT_LABEL, &lv_font_montserrat_16));
    PS_CHECK(style_font_is(M3E_TEXT_BODY, &lv_font_montserrat_20));
    PS_CHECK(style_font_is(M3E_TEXT_TITLE, &lv_font_montserrat_24));
    PS_CHECK(style_font_is(M3E_TEXT_HEADLINE, &lv_font_montserrat_34));

    m3e_tokens_set_scale_pct(124);
    PS_CHECK(m3e_panel_dp(800) == 645 && m3e_panel_dp(480) == 387);
    PS_CHECK(style_font_is(M3E_TEXT_LABEL, m3e_font_resolve(&lv_font_montserrat_14)));
    PS_CHECK(style_font_is(M3E_TEXT_BODY, m3e_font_resolve(&lv_font_montserrat_16)));
    PS_CHECK(style_font_is(M3E_TEXT_TITLE, m3e_font_resolve(&lv_font_montserrat_20)));

    m3e_tokens_set_scale_pct(10);
    PS_CHECK(m3e_tokens_scale_pct() == 78);
    PS_CHECK(m3e_scale_px(10) == 8);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_10) == &lv_font_montserrat_10);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_28) == &lv_font_montserrat_22);

    m3e_tokens_set_scale_pct(999);
    PS_CHECK(m3e_tokens_scale_pct() == 135);
    PS_CHECK(m3e_scale_px(INT32_MAX) == INT32_MAX);
    PS_CHECK(m3e_scale_px(INT32_MIN) == INT32_MIN);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_28) == &lv_font_montserrat_36);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_36) == &lv_font_montserrat_36);
    PS_CHECK(style_font_is(M3E_TEXT_TITLE, &lv_font_montserrat_28));

    m3e_tokens_set_scale_pct(100);
    PS_CHECK(m3e_tokens_scale_pct() == 100);
    PS_CHECK(m3e_scale_px(10) == 10);
    PS_CHECK(m3e_space(4) == 16);
    PS_CHECK(m3e_shape_radius(M3E_SHAPE_MD) == 12);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_12) == &lv_font_montserrat_12);
    PS_CHECK(m3e_font_resolve(&lv_font_montserrat_22) == &lv_font_montserrat_22);
    PS_CHECK(style_font_is(M3E_TEXT_LABEL, &lv_font_montserrat_14));
}

static void check_nav_click(void) {
    static uint8_t draw[320 * 10 * 2];
    m3e_nav_item_t items[3] = {
        {"A", "1", M3E_ICON_NONE}, {"B", "2", M3E_ICON_NONE}, {"C", "3", M3E_ICON_NONE}};
    lv_display_t *display = lv_display_create(320, 240);
    lv_obj_t *screen;
    lv_obj_t *nav;
    lv_obj_t *button;
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    screen = lv_obj_create(NULL);
    nav = m3e_nav_create(screen, items, 3);
    PS_CHECK(screen != NULL);
    PS_CHECK(nav != NULL);
    PS_CHECK(m3e_nav_selected(nav) == 0);
    button = lv_obj_get_child(nav, 2);
    PS_CHECK(button != NULL);
    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    PS_CHECK(m3e_nav_selected(nav) == 2);
    lv_obj_delete(screen);
    lv_display_delete(display);
}

static void check_overlay(void) {
    static uint8_t draw[320 * 10 * 2];
    lv_display_t *display = lv_display_create(480, 320);
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_obj_t *screen = lv_obj_create(NULL);
    PS_CHECK(screen != NULL);
    PS_CHECK(m3e_overlay_create(NULL, M3E_ROLE_SURFACE_CONTAINER, M3E_SHAPE_MD, LV_OPA_80) == NULL);
    lv_obj_t *pill = m3e_overlay_pill_create(screen);
    lv_obj_t *scrim = m3e_overlay_scrim_create(screen);
    lv_obj_t *custom =
        m3e_overlay_create(screen, M3E_ROLE_SURFACE_CONTAINER, M3E_SHAPE_LG, LV_OPA_70);
    PS_CHECK(pill != NULL && scrim != NULL && custom != NULL);
    PS_CHECK(lv_obj_get_parent(pill) == screen);
    PS_CHECK(!lv_obj_is_clickable(pill));
    PS_CHECK(lv_obj_get_style_radius(pill, LV_PART_MAIN) == LV_RADIUS_CIRCLE);
    PS_CHECK(lv_obj_get_style_radius(scrim, LV_PART_MAIN) == m3e_shape_radius(M3E_SHAPE_MD));
    PS_CHECK(lv_obj_get_style_radius(custom, LV_PART_MAIN) == m3e_shape_radius(M3E_SHAPE_LG));
    PS_CHECK(lv_obj_get_style_bg_opa(pill, LV_PART_MAIN) == LV_OPA_80);
    PS_CHECK(lv_obj_get_style_bg_opa(scrim, LV_PART_MAIN) == LV_OPA_80);
    PS_CHECK(lv_obj_get_style_bg_opa(custom, LV_PART_MAIN) == LV_OPA_70);
    lv_obj_delete(screen);
    lv_display_delete(display);
}

static const char *graph_grid_text(lv_obj_t *graph, int index) {
    lv_obj_t *label = lv_obj_get_child(graph, index);
    return label ? lv_label_get_text(label) : "";
}

static void check_graph_dial(void) {
    static uint8_t draw[320 * 10 * 2];
    lv_display_t *display = lv_display_create(480, 320);
    lv_obj_t *screen;
    lv_obj_t *graph;
    lv_obj_t *dial;
    m3e_graph_series_t *a;
    m3e_graph_series_t *b;
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    screen = lv_obj_create(NULL);
    PS_CHECK(screen != NULL);
    graph = m3e_temp_graph_create(screen, 20, 230);
    PS_CHECK(graph != NULL);
    a = m3e_graph_add_series_rgb(graph, m3e_series_rgb(M3E_SERIES_T0));
    b = m3e_graph_add_series_rgb(graph, m3e_series_rgb(M3E_SERIES_BED));
    PS_CHECK(a != NULL && b != NULL);
    PS_CHECK(m3e_graph_visible_count(graph) == 2);
    m3e_graph_set_series_visible(a, false);
    PS_CHECK(!m3e_graph_series_visible(a));
    PS_CHECK(m3e_graph_series_visible(b));
    PS_CHECK(m3e_graph_visible_count(graph) == 1);
    m3e_graph_set_series_visible(a, true);
    PS_CHECK(m3e_graph_visible_count(graph) == 2);
    PS_CHECK(m3e_series_rgb(M3E_SERIES_T0) == 0xEF4444u);
    PS_CHECK(m3e_series_rgb(M3E_SERIES_BED) == 0x38BDF8u);

    /* Auto-range grid labels must match the pushed T0 bounds immediately. */
    m3e_temp_graph_set_auto(graph, true);
    m3e_graph_push_series(a, 200);
    PS_CHECK(strcmp(graph_grid_text(graph, 0), "215") == 0);
    PS_CHECK(strcmp(graph_grid_text(graph, 3), "190") == 0);
    m3e_graph_push_series(a, 250);
    PS_CHECK(strcmp(graph_grid_text(graph, 0), "265") == 0);
    PS_CHECK(strcmp(graph_grid_text(graph, 3), "190") == 0);

    dial = m3e_temp_dial_create(screen, 0, 300);
    PS_CHECK(dial != NULL);
    m3e_temp_dial_set_value(dial, 205);
    PS_CHECK(m3e_temp_dial_get_value(dial) == 205);
    PS_CHECK(m3e_temp_dial_step(dial, 10) == 215);
    PS_CHECK(m3e_temp_dial_step(dial, 200) == 300);
    PS_CHECK(m3e_temp_dial_step(dial, -400) == 0);
    m3e_temp_dial_set_value(dial, 999);
    PS_CHECK(m3e_temp_dial_get_value(dial) == 300);
    lv_obj_delete(screen);
    lv_display_delete(display);
}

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

int main(void) {
    lv_init();
    check_mode(M3E_MODE_DARK);
    check_mode(M3E_MODE_LIGHT);
    check_scale();

    PS_CHECK(m3e_space(0) == 0);
    PS_CHECK(m3e_space(4) == 16);
    PS_CHECK(m3e_space(-2) == -8);
    PS_CHECK(m3e_shape_radius(M3E_SHAPE_NONE) == 0);
    PS_CHECK(m3e_shape_radius(M3E_SHAPE_MD) == 12);
    PS_CHECK(m3e_shape_radius(M3E_SHAPE_FULL) == LV_RADIUS_CIRCLE);
    PS_CHECK(m3e_shape_radius((m3e_shape_t)-3) == 12);

    m3e_motion_set_mode(M3E_MOTION_OFF);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_SPATIAL, 200) == 0);
    m3e_motion_set_mode(M3E_MOTION_ESSENTIAL);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_SPATIAL, 200) == 150);
    m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_SPATIAL, 200) == 220);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_EFFECTS, 200) == 200);
    PS_CHECK(m3e_motion_get_speed() == 100);
    m3e_motion_set_speed(150);
    PS_CHECK(m3e_motion_get_speed() == 150);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_SPATIAL, 200) == 146);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_EFFECTS, 200) == 133);
    m3e_motion_set_speed(70);
    PS_CHECK(m3e_motion_get_speed() == 70);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_SPATIAL, 200) == 314);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_EFFECTS, 200) == 285);
    m3e_motion_set_speed(10);
    PS_CHECK(m3e_motion_get_speed() == 50);
    m3e_motion_set_speed(999);
    PS_CHECK(m3e_motion_get_speed() == 200);
    m3e_motion_set_mode(M3E_MOTION_OFF);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_SPATIAL, 200) == 0);
    m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
    m3e_motion_set_speed(100);
    PS_CHECK(m3e_motion_duration(M3E_SPRING_SPATIAL, 200) == 220);
    check_nav_click();
    check_overlay();
    check_graph_dial();
    check_toast();
    check_hold();
    check_temp_stepper();

    return ps_test_report("m3e");
}
