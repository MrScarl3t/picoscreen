/*
 * Purpose: verifies m3e token contrast, spacing/radius scales, and motion policy mapping.
 * Ownership: test owns no persistent state; LVGL is initialised once for the run.
 * Threading: single-threaded; no display or indev is created.
 * Lifetime: static LVGL state lives for the process.
 * Related: libs/m3e/include/m3e/m3e_tokens.h, m3e_motion.h, tests/ps_test_util.h.
 */
#include <math.h>
#include <stdio.h>

#include "lvgl.h"

#include "m3e/m3e_motion.h"
#include "m3e/m3e_nav.h"
#include "m3e/m3e_tokens.h"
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

static void check_nav_click(void) {
    static uint8_t draw[320 * 10 * 2];
    m3e_nav_item_t items[3] = {{"A", "1"}, {"B", "2"}, {"C", "3"}};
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

int main(void) {
    lv_init();
    check_mode(M3E_MODE_DARK);
    check_mode(M3E_MODE_LIGHT);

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
    check_nav_click();

    return ps_test_report("m3e");
}
