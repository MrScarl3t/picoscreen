/*
 * Purpose: verifies the geometry and interaction of shared Expressive components.
 * Ownership: test owns its display and associated input device.
 * Thread/reentrancy: single LVGL thread only.
 * Allocation/lifetime: all widgets and timers are deleted at test teardown.
 * Related: test_m3e.c, ui/widgets/ps_ui_widgets.h.
 */
#include "ps_test_util.h"
#include "ui/widgets/ps_ui_widgets.h"

static lv_point_t pointer;
static bool pressed;

static void read_pointer(lv_indev_t *indev, lv_indev_data_t *data) {
    (void)indev;
    data->point = pointer;
    data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *map) {
    (void)area;
    (void)map;
    lv_display_flush_ready(disp);
}

static void tick(uint32_t time) {
    for (uint32_t t = 0; t < time; t += 16) {
        lv_tick_inc(16);
        lv_timer_handler();
    }
}

static void input_at(lv_indev_t *indev, int32_t x, int32_t y, bool down) {
    pointer = (lv_point_t){x, y};
    pressed = down;
    lv_indev_read(indev);
}

static void slider_ready(lv_event_t *event) {
    int *count = lv_event_get_user_data(event);
    ++*count;
}

static void check_slider(lv_obj_t *screen, lv_indev_t *indev, lv_display_t *display) {
    lv_obj_t *slider = ps_ui_m3_slider_safe_create(screen, 0, 100, 10);
    int ready = 0;
    lv_obj_add_event_cb(slider, slider_ready, LV_EVENT_READY, &ready);
    lv_obj_update_layout(screen);
    lv_refr_now(display);
    lv_area_t area;
    lv_obj_get_coords(slider, &area);
    int32_t y = (area.y1 + area.y2) / 2;
    int32_t inset = m3_dp(ps_ui_m3_context()->density, 16.0f);
    int32_t x = area.x1 + inset + ((area.x2 - area.x1 - 2 * inset) * 3 + 2) / 4;

    input_at(indev, x, y, true);
    input_at(indev, x, y, false);
    PS_CHECK(ps_ui_m3_slider_is_animating(slider));
    PS_CHECK(ps_ui_m3_slider_get_value(slider) == 10);
    PS_CHECK(ps_ui_m3_slider_get_target(slider) == 75);
    PS_CHECK(ready == 0);
    tick(64);
    int32_t value = ps_ui_m3_slider_get_value(slider);
    PS_CHECK(value > 10 && value < 75);
    tick(240);
    PS_CHECK(ps_ui_m3_slider_get_value(slider) == 75);
    PS_CHECK(!ps_ui_m3_slider_is_animating(slider));
    PS_CHECK(ready == 1);

    input_at(indev, x, y, true);
    input_at(indev, (area.x1 + area.x2) / 2, y, true);
    PS_CHECK(!ps_ui_m3_slider_is_animating(slider));
    value = ps_ui_m3_slider_get_value(slider);
    PS_CHECK(value >= 49 && value <= 51);
    PS_CHECK(ready == 1);
    input_at(indev, (area.x1 + area.x2) / 2, y, false);
    PS_CHECK(ready == 2);

    ps_ui_m3_slider_animate_to(slider, 95, 240);
    tick(64);
    value = ps_ui_m3_slider_get_value(slider);
    PS_CHECK(value > 51 && value < 95);
    lv_obj_delete(lv_obj_get_parent(slider));
    tick(250);
    PS_CHECK(ready == 2);
}

static void check_button(lv_obj_t *screen) {
    lv_obj_t *button = ps_ui_m3_button_create(screen, "Action", PS_UI_M3_BUTTON_TONAL);
    lv_obj_t *face = lv_obj_get_child(button, 1);
    const m3_density_t density = ps_ui_m3_context()->density;
    lv_refr_now(lv_obj_get_display(screen));
    int32_t rest = m3_dp(density, ps_ui_m3_compact() ? 16.0f : 20.0f);
    int32_t down = m3_dp(density, 8.0f);
    PS_CHECK(lv_obj_get_style_radius(face, 0) == rest);
    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    tick(32);
    int32_t middle = lv_obj_get_style_radius(face, 0);
    if (ps_ui_m3_motion_suspended())
        PS_CHECK(middle == down);
    else
        PS_CHECK(middle > down && middle < rest);
    tick(400);
    PS_CHECK(lv_obj_get_style_radius(face, 0) == down);
    lv_obj_send_event(button, LV_EVENT_RELEASED, NULL);
    tick(400);
    PS_CHECK(lv_obj_get_style_radius(face, 0) == rest);
    lv_obj_delete(button);
}

static void check_filter_and_shadows(lv_obj_t *screen) {
    lv_obj_t *card = ps_ui_m3_card_create(screen, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_t *body = ps_ui_m3_card_body(card);
    PS_CHECK(lv_obj_is_overflow_visible(body));
    int32_t extent = 0;
    lv_obj_send_event(body, LV_EVENT_REFR_EXT_DRAW_SIZE, &extent);
    PS_CHECK(extent >= ps_ui_m3_scale_px(18));
    lv_obj_t *bar = ps_ui_m3_filter_bar_create(body);
    lv_obj_t *a = ps_ui_m3_filter_bar_add(bar, "Bed Mesh", false, NULL, NULL);
    lv_obj_t *b = ps_ui_m3_filter_bar_add(bar, "Purge Line", false, NULL, NULL);
    lv_obj_update_layout(screen);
    int32_t old_x = lv_obj_get_x(b);
    int32_t old_w = lv_obj_get_width(b);
    lv_obj_add_state(a, LV_STATE_CHECKED);
    lv_obj_send_event(a, LV_EVENT_VALUE_CHANGED, NULL);
    tick(300);
    lv_obj_update_layout(screen);
    PS_CHECK(lv_obj_get_x(b) == old_x && lv_obj_get_width(b) == old_w);
    PS_CHECK(lv_obj_get_style_radius(a, 0) == ps_ui_m3_scale_px(8));
    lv_obj_delete(card);
}

static void check_connected_selection(lv_obj_t *screen) {
    lv_obj_t *bar = ps_ui_m3_connected_group_create(screen);
    lv_obj_t *a = ps_ui_m3_connected_group_add(bar, "1", true, NULL, NULL);
    lv_obj_t *b = ps_ui_m3_connected_group_add(bar, "5", false, NULL, NULL);
    lv_obj_t *c = ps_ui_m3_connected_group_add(bar, "10", false, NULL, NULL);
    lv_obj_t *b_face = lv_obj_get_child(b, 1);
    const m3_density_t density = ps_ui_m3_context()->density;
    int32_t inner = m3_dp(density, 8.0f);
    lv_obj_update_layout(screen);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_EXPRESSIVE);
    ps_ui_m3_connected_group_select(bar, 2, true);
    PS_CHECK(lv_obj_has_state(c, LV_STATE_CHECKED));
    PS_CHECK(!lv_obj_has_state(a, LV_STATE_CHECKED));
    PS_CHECK(lv_anim_get(bar, NULL) == NULL);
    PS_CHECK(lv_obj_get_style_radius(b_face, 0) == inner);
    PS_CHECK(lv_color_eq(lv_obj_get_style_text_color(lv_obj_get_child(c, 0), 0),
                         ps_ui_m3_role_color(PS_UI_M3_ROLE_ON_SECONDARY)));
    tick(48);
    ps_ui_m3_connected_group_select(bar, 1, true);
    PS_CHECK(lv_anim_get(bar, NULL) == NULL);
    PS_CHECK(lv_obj_has_state(b, LV_STATE_CHECKED));
    tick(48);
    PS_CHECK(lv_obj_get_style_radius(b_face, 0) > inner);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_OFF);
    ps_ui_m3_connected_group_select(bar, 0, true);
    PS_CHECK(lv_anim_get(bar, NULL) == NULL);
    PS_CHECK(lv_obj_has_state(a, LV_STATE_CHECKED));
    PS_CHECK(lv_obj_get_style_radius(b_face, 0) == inner);
    lv_obj_delete(bar);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_EXPRESSIVE);
}

static void check_legends(lv_obj_t *screen) {
    static const uint32_t seeds[] = {0x3B82F6u, 0xEF4444u, 0x10B981u,
                                     0xF59E0Bu, 0x8B5CF6u, 0x06B6D4u};
    for (int light = 0; light < 2; ++light) {
        for (size_t i = 0; i < sizeof(seeds) / sizeof(seeds[0]); ++i) {
            ps_ui_m3_tokens_retheme(seeds[i], light ? PS_UI_M3_MODE_LIGHT : PS_UI_M3_MODE_DARK);
            lv_color_t expected = lv_color_hex(ps_ui_m3_series_rgb(PS_UI_M3_SERIES_T0));
            lv_obj_t *pill = ps_ui_m3_series_legend_create(screen, PS_UI_M3_SERIES_T0, "T0");
            lv_color_t dot = lv_obj_get_style_bg_color(lv_obj_get_child(pill, 0), 0);
            lv_color_t surface = ps_ui_m3_role_color(PS_UI_M3_ROLE_SURFACE_LOW);
            PS_CHECK(lv_color_eq(dot, expected));
            PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(pill, 0),
                                 lv_color_mix(expected, surface, LV_OPA_10)));
            PS_CHECK(lv_color_eq(lv_obj_get_style_border_color(pill, 0),
                                 lv_color_mix(expected, surface, LV_OPA_40)));
            lv_obj_delete(pill);
        }
    }
}

void test_ps_ui_m3_expressive(void);

void test_ps_ui_m3_expressive(void) {
    static uint16_t pixels[320 * 240];
    lv_display_t *display = lv_display_create(320, 240);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, pixels, NULL, sizeof(pixels), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_pointer);
    lv_indev_set_mode(indev, LV_INDEV_MODE_EVENT);
    lv_obj_t *screen = lv_display_get_screen_active(display);
    check_slider(screen, indev, display);
    check_button(screen);
    check_filter_and_shadows(screen);
    check_connected_selection(screen);
    check_legends(screen);
    lv_indev_delete(indev);
    lv_display_delete(display);
}
