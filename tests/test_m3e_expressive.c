/*
 * Purpose: verifies the geometry and interaction of shared Expressive components.
 * Ownership: test owns its display and associated input device.
 * Thread/reentrancy: single LVGL thread only.
 * Allocation/lifetime: all widgets and timers are deleted at test teardown.
 * Related: test_m3e.c, libs/m3e.
 */
#include "m3e/m3e.h"
#include "ps_test_util.h"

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

static void check_slider(lv_obj_t *screen, lv_indev_t *indev, lv_display_t *display) {
    lv_obj_t *slider = m3e_slider_safe_create(screen, 0, 100, 10);
    lv_obj_update_layout(screen);
    lv_refr_now(display);
    lv_area_t area;
    lv_obj_get_coords(slider, &area);
    int32_t y = (area.y1 + area.y2) / 2;
    int32_t x = area.x1 + (area.x2 - area.x1) * 3 / 4;

    input_at(indev, x, y, true);
    input_at(indev, x, y, false);
    PS_CHECK(m3e_slider_is_animating(slider));
    PS_CHECK(lv_slider_get_value(slider) == 10);
    tick(64);
    PS_CHECK(lv_slider_get_value(slider) > 10 && lv_slider_get_value(slider) < 75);
    tick(240);
    PS_CHECK(lv_slider_get_value(slider) == 75);
    PS_CHECK(!m3e_slider_is_animating(slider));

    input_at(indev, x, y, true);
    input_at(indev, (area.x1 + area.x2) / 2, y, true);
    PS_CHECK(!m3e_slider_is_animating(slider));
    PS_CHECK(lv_slider_get_value(slider) >= 49 && lv_slider_get_value(slider) <= 51);
    input_at(indev, (area.x1 + area.x2) / 2, y, false);

    m3e_slider_animate_to(slider, 95, 240);
    tick(64);
    PS_CHECK(lv_slider_get_value(slider) > 51 && lv_slider_get_value(slider) < 95);
    lv_obj_delete(lv_obj_get_parent(slider));
    tick(250);
}

static void check_button(lv_obj_t *screen) {
    lv_obj_t *button = m3e_button_create(screen, "Action", M3E_BUTTON_TONAL);
    lv_refr_now(lv_obj_get_display(screen));
    int32_t rest = m3e_scale_px(12);
    int32_t down = m3e_scale_px(6);
    PS_CHECK(lv_obj_get_style_radius(button, 0) == rest);
    lv_obj_add_state(button, LV_STATE_PRESSED);
    tick(32);
    int32_t middle = lv_obj_get_style_radius(button, 0);
    PS_CHECK(middle > down && middle < rest);
    tick(160);
    PS_CHECK(lv_obj_get_style_radius(button, 0) == down);
    lv_obj_remove_state(button, LV_STATE_PRESSED);
    tick(224);
    PS_CHECK(lv_obj_get_style_radius(button, 0) == rest);
    lv_obj_delete(button);
}

static void check_filter_and_shadows(lv_obj_t *screen) {
    lv_obj_t *card = m3e_card_create(screen, M3E_CARD_STANDARD);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_t *body = m3e_card_body(card);
    PS_CHECK(lv_obj_is_overflow_visible(body));
    int32_t extent = 0;
    lv_obj_send_event(body, LV_EVENT_REFR_EXT_DRAW_SIZE, &extent);
    PS_CHECK(extent >= m3e_scale_px(18));
    lv_obj_t *bar = m3e_filter_bar_create(body);
    lv_obj_t *a = m3e_filter_bar_add(bar, "Bed Mesh", false, NULL, NULL);
    lv_obj_t *b = m3e_filter_bar_add(bar, "Purge Line", false, NULL, NULL);
    lv_obj_update_layout(screen);
    int32_t old_x = lv_obj_get_x(b);
    int32_t old_w = lv_obj_get_width(b);
    lv_obj_add_state(a, LV_STATE_CHECKED);
    lv_obj_send_event(a, LV_EVENT_VALUE_CHANGED, NULL);
    tick(300);
    lv_obj_update_layout(screen);
    PS_CHECK(lv_obj_get_x(b) == old_x && lv_obj_get_width(b) == old_w);
    PS_CHECK(lv_obj_get_style_radius(a, 0) == m3e_scale_px(8));
    lv_obj_delete(card);
}

static void check_connected_indicator(lv_obj_t *screen) {
    lv_obj_t *bar = m3e_connected_group_create(screen);
    lv_obj_t *a = m3e_connected_group_add(bar, "1", true, NULL, NULL);
    lv_obj_t *b = m3e_connected_group_add(bar, "5", false, NULL, NULL);
    lv_obj_t *c = m3e_connected_group_add(bar, "10", false, NULL, NULL);
    lv_obj_update_layout(screen);
    m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
    m3e_connected_group_select(bar, 2, true);
    PS_CHECK(lv_obj_has_state(c, LV_STATE_CHECKED));
    PS_CHECK(!lv_obj_has_state(a, LV_STATE_CHECKED));
    PS_CHECK(lv_anim_get(bar, NULL) != NULL);
    tick(48);
    m3e_connected_group_select(bar, 1, true);
    PS_CHECK(lv_anim_get(bar, NULL) != NULL);
    PS_CHECK(lv_obj_has_state(b, LV_STATE_CHECKED));
    m3e_motion_set_mode(M3E_MOTION_OFF);
    m3e_connected_group_select(bar, 0, true);
    PS_CHECK(lv_anim_get(bar, NULL) == NULL);
    PS_CHECK(lv_obj_has_state(a, LV_STATE_CHECKED));
    lv_obj_delete(bar);
    m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
}

static unsigned timers(void) {
    unsigned count = 0;
    for (lv_timer_t *timer = lv_timer_get_next(NULL); timer; timer = lv_timer_get_next(timer))
        ++count;
    return count;
}

static void check_spool(lv_obj_t *screen, lv_display_t *display) {
    unsigned idle = timers();
    lv_obj_t *spool = m3e_spool_ring_create(screen, 72);
    m3e_spool_ring_set_color(spool, 0xDE7639u);
    lv_refr_now(display);
    PS_CHECK(timers() == idle);
    lv_obj_t *image = lv_obj_get_child(spool, 0);
    const lv_image_dsc_t *dsc = lv_image_get_src(image);
    PS_CHECK(dsc && dsc->header.cf == LV_COLOR_FORMAT_ARGB8888);
    const uint32_t *pixels = (const uint32_t *)dsc->data;
    PS_CHECK(pixels[0] == 0u);
    uint32_t checksum = 0;
    const int32_t samples[] = {0, 18, 48, 74, 92, 100};
    for (size_t j = 0; j < sizeof(samples) / sizeof(samples[0]); ++j) {
        m3e_spool_ring_set_value(spool, samples[j]);
        uint32_t next = 0;
        for (size_t i = 0; i < dsc->data_size / sizeof(*pixels); ++i)
            next = next * 33U + pixels[i];
        PS_CHECK(next != checksum);
        checksum = next;
    }
    m3e_spool_ring_set_active(spool, true);
    lv_refr_now(display);
    PS_CHECK(timers() == idle + 1);
    m3e_motion_set_decorations_paused(true);
    tick(48);
    PS_CHECK(timers() == idle);
    m3e_motion_set_decorations_paused(false);
    lv_obj_invalidate(spool);
    lv_refr_now(display);
    PS_CHECK(timers() == idle + 1);
    m3e_spool_ring_set_paused(spool, true);
    PS_CHECK(timers() == idle);
    lv_obj_delete(spool);
    PS_CHECK(timers() == idle);
}

static void check_legends(lv_obj_t *screen) {
    static const uint32_t seeds[] = {0x3B82F6u, 0xEF4444u, 0x10B981u,
                                     0xF59E0Bu, 0x8B5CF6u, 0x06B6D4u};
    for (int light = 0; light < 2; ++light) {
        for (size_t i = 0; i < sizeof(seeds) / sizeof(seeds[0]); ++i) {
            m3e_tokens_retheme(seeds[i], light ? M3E_MODE_LIGHT : M3E_MODE_DARK);
            lv_color_t expected = lv_color_hex(m3e_series_rgb(M3E_SERIES_T0));
            lv_obj_t *pill = m3e_series_legend_create(screen, M3E_SERIES_T0, "T0");
            lv_color_t dot = lv_obj_get_style_bg_color(lv_obj_get_child(pill, 0), 0);
            lv_color_t surface = m3e_color(M3E_ROLE_SURFACE_LOW);
            PS_CHECK(lv_color_eq(dot, expected));
            PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(pill, 0),
                                 lv_color_mix(expected, surface, LV_OPA_10)));
            PS_CHECK(lv_color_eq(lv_obj_get_style_border_color(pill, 0),
                                 lv_color_mix(expected, surface, LV_OPA_40)));
            lv_obj_delete(pill);
        }
    }
}

void test_m3e_expressive(void);

void test_m3e_expressive(void) {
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
    check_connected_indicator(screen);
    check_spool(screen, display);
    check_legends(screen);
    lv_indev_delete(indev);
    lv_display_delete(display);
}
