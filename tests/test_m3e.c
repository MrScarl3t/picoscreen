/*
 * Purpose: verifies Material 3 token contrast, spacing/radius scales, and motion policy mapping.
 * Ownership: test owns no persistent state; LVGL is initialised once for the run.
 * Threading: single-threaded; no display or indev is created.
 * Lifetime: static LVGL state lives for the process.
 * Related: ui/ps_ui_m3.h, ui/widgets/ps_ui_widgets.h, tests/ps_test_util.h.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "lvgl.h"

#include "core/ps_budget.h"
#include "core/ps_ui_palette.h"
#include "ps_test_util.h"
#include "test_m3e_interactions.h"
#include "ui/widgets/ps_ui_widgets.h"

static void check_mode(uint32_t seed, ps_ui_m3_mode_t mode) {
    ps_ui_m3_tokens_init(seed, mode);
    PS_CHECK(ps_ui_m3_role_contrast(PS_UI_M3_ROLE_ON_SURFACE, PS_UI_M3_ROLE_SURFACE) >= 4.5);
    PS_CHECK(ps_ui_m3_role_contrast(PS_UI_M3_ROLE_ON_SURFACE_VARIANT, PS_UI_M3_ROLE_SURFACE) >=
             4.5);
    PS_CHECK(ps_ui_m3_role_contrast(PS_UI_M3_ROLE_OUTLINE, PS_UI_M3_ROLE_SURFACE) >= 3.0);
    PS_CHECK(ps_ui_m3_role_contrast(PS_UI_M3_ROLE_ON_PRIMARY, PS_UI_M3_ROLE_PRIMARY) >= 4.5);
    PS_CHECK(ps_ui_m3_role_contrast(PS_UI_M3_ROLE_ON_WARNING, PS_UI_M3_ROLE_WARNING) >= 4.5);
    PS_CHECK(ps_ui_m3_role_rgb(PS_UI_M3_ROLE_PRIMARY) != ps_ui_m3_role_rgb(PS_UI_M3_ROLE_SURFACE));
    PS_CHECK(ps_ui_m3_role_rgb((ps_ui_m3_role_t)PS_UI_M3_ROLE_COUNT) == 0);
    PS_CHECK(ps_ui_m3_role_rgb((ps_ui_m3_role_t)-1) == 0);

    const m3_colors_t *colors = &ps_ui_m3_context()->colors;
    uint32_t inverse_primary = lv_color_to_u32(colors->inverse_primary);
    uint32_t inverse_surface = lv_color_to_u32(colors->inverse_surface);
    double primary_luminance = ps_ui_color_luminance(lv_color_to_u32(colors->primary));
    double inverse_luminance = ps_ui_color_luminance(inverse_primary);
    PS_CHECK(mode == PS_UI_M3_MODE_DARK ? inverse_luminance < primary_luminance
                                        : inverse_luminance > primary_luminance);
    PS_CHECK(ps_ui_color_contrast(inverse_primary, inverse_surface) >= 4.5);

    /* Same seed and mode must retheme deterministically. */
    uint32_t first = ps_ui_m3_role_rgb(PS_UI_M3_ROLE_PRIMARY);
    ps_ui_m3_tokens_set_mode(mode == PS_UI_M3_MODE_DARK ? PS_UI_M3_MODE_LIGHT : PS_UI_M3_MODE_DARK);
    ps_ui_m3_tokens_retheme(seed, mode);
    PS_CHECK(first == ps_ui_m3_role_rgb(PS_UI_M3_ROLE_PRIMARY));
}

static bool style_font_is(ps_ui_m3_text_role_t role, const lv_font_t *expected) {
    lv_style_value_t v;
    if (lv_style_get_prop(ps_ui_m3_text_style(role), LV_STYLE_TEXT_FONT, &v) != LV_STYLE_RES_FOUND)
        return false;
    return v.ptr == expected;
}

static void check_scale(void) {
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == 100);
    PS_CHECK(ps_ui_m3_scale_px(10) == 10);
    PS_CHECK(ps_ui_m3_scale_px(-10) == -10);
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(12)) == ps_ui_m3_font_base(12));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(18)) == ps_ui_m3_font_base(18));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(22)) == ps_ui_m3_font_base(22));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(&lv_font_unscii_16) == &lv_font_unscii_16);
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_LABEL, ps_ui_m3_font_base(14)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_BODY, ps_ui_m3_font_base(16)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_TITLE, ps_ui_m3_font_base(22)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_HEADLINE, ps_ui_m3_font_base(28)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_MICRO, ps_ui_m3_font_base(12)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_CAPTION, ps_ui_m3_font_base(12)));

    ps_ui_m3_tokens_set_scale_pct(120);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == 120);
    PS_CHECK(ps_ui_m3_scale_px(10) == 12);
    PS_CHECK(ps_ui_m3_scale_px(-10) == -12);
    PS_CHECK(ps_ui_m3_space(1) == 5);
    PS_CHECK(ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_MD) == 14);
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(10)) == ps_ui_m3_font_base(12));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(12)) == ps_ui_m3_font_base(14));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(14)) == ps_ui_m3_font_base(16));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(16)) == ps_ui_m3_font_base(20));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(20)) == ps_ui_m3_font_base(24));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(24)) == ps_ui_m3_font_base(28));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(28)) == ps_ui_m3_font_base(34));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(36)) == ps_ui_m3_font_base(36));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_MICRO, ps_ui_m3_font_base(14)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_CAPTION, ps_ui_m3_font_base(14)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_LABEL, ps_ui_m3_font_base(16)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_BODY, ps_ui_m3_font_base(20)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_TITLE, ps_ui_m3_font_base(28)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_HEADLINE, ps_ui_m3_font_base(34)));

    ps_ui_m3_tokens_set_scale_pct(124);
    PS_CHECK(ps_ui_m3_panel_dp(800) == 645 && ps_ui_m3_panel_dp(480) == 387);
    PS_CHECK(
        style_font_is(PS_UI_M3_TEXT_LABEL, ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(14))));
    PS_CHECK(
        style_font_is(PS_UI_M3_TEXT_BODY, ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(16))));
    PS_CHECK(
        style_font_is(PS_UI_M3_TEXT_TITLE, ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(22))));

    ps_ui_m3_tokens_set_scale_pct(10);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == 78);
    PS_CHECK(ps_ui_m3_scale_px(10) == 8);
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(10)) == ps_ui_m3_font_base(10));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(28)) == ps_ui_m3_font_base(22));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_MICRO, ps_ui_m3_font_base(12)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_CAPTION, ps_ui_m3_font_base(12)));
    ps_ui_m3_tokens_set_font_family(PS_UI_M3_FONT_COMPACT);
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_MICRO, ps_ui_m3_font_base(12)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_CAPTION, ps_ui_m3_font_base(12)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_LABEL, ps_ui_m3_font_base(12)));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_BODY, ps_ui_m3_font_base(12)));
    ps_ui_m3_tokens_set_font_family(PS_UI_M3_FONT_SANS);

    ps_ui_m3_tokens_set_scale_pct(999);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == 135);
    PS_CHECK(ps_ui_m3_scale_px(INT32_MAX) == INT32_MAX);
    PS_CHECK(ps_ui_m3_scale_px(INT32_MIN) == INT32_MIN);
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(28)) == ps_ui_m3_font_base(36));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(36)) == ps_ui_m3_font_base(36));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_TITLE, ps_ui_m3_font_base(30)));

    ps_ui_m3_tokens_set_scale_pct(100);
    PS_CHECK(ps_ui_m3_tokens_scale_pct() == 100);
    PS_CHECK(ps_ui_m3_scale_px(10) == 10);
    PS_CHECK(ps_ui_m3_space(4) == 16);
    PS_CHECK(ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_MD) == 12);
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(12)) == ps_ui_m3_font_base(12));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(22)) == ps_ui_m3_font_base(22));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_LABEL, ps_ui_m3_font_base(14)));
    ps_ui_m3_tokens_set_font_family(PS_UI_M3_FONT_COMPACT);
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(14)) == ps_ui_m3_font_base(12));
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_BODY, ps_ui_m3_font_base(14)));
    PS_CHECK(ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(10)) == ps_ui_m3_font_base(10));
    ps_ui_m3_tokens_set_font_family(PS_UI_M3_FONT_SANS);
    PS_CHECK(style_font_is(PS_UI_M3_TEXT_LABEL, ps_ui_m3_font_base(14)));
}

static void check_nav_click(void) {
    static uint8_t draw[320 * 10 * 2];
    ps_ui_m3_nav_item_t items[3] = {{"A", "1", PS_UI_M3_ICON_NONE},
                                    {"B", "2", PS_UI_M3_ICON_NONE},
                                    {"C", "3", PS_UI_M3_ICON_NONE}};
    lv_display_t *display = lv_display_create(320, 240);
    lv_obj_t *screen;
    lv_obj_t *nav;
    lv_obj_t *button;
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    screen = lv_obj_create(NULL);
    nav = ps_ui_m3_nav_create(screen, items, 3);
    PS_CHECK(screen != NULL);
    PS_CHECK(nav != NULL);
    PS_CHECK(ps_ui_m3_nav_selected(nav) == 0);
    ps_ui_m3_nav_set_visible_mask(nav, (1u << 0) | (1u << 2));
    PS_CHECK(ps_ui_m3_nav_item_icon_anchor(nav, 1) == NULL);
    lv_obj_t *icon = ps_ui_m3_nav_item_icon_anchor(nav, 2);
    button = icon ? lv_obj_get_parent(icon) : NULL;
    PS_CHECK(button != NULL);
    if (button)
        lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_ui_m3_nav_selected(nav) == 2);
    lv_obj_delete(screen);
    lv_display_delete(display);
}

static void check_nav_adaptive_and_ring(void) {
    static uint8_t draw[320 * 10 * 2];
    ps_ui_m3_nav_item_t items[2] = {{"A", "One", PS_UI_M3_ICON_NONE},
                                    {"B", "Two", PS_UI_M3_ICON_NONE}};
    lv_display_t *display = lv_display_create(480, 320);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_screen_load(screen);
    lv_obj_t *nav = ps_ui_m3_nav_create(screen, items, 2);
    lv_obj_t *ring = ps_ui_m3_ring_create(screen, 48);
    PS_CHECK(nav != NULL && ring != NULL);
    ps_ui_m3_nav_set_adaptive(nav, true);
    lv_obj_set_size(nav, 480, 320);
    lv_obj_update_layout(nav);
    PS_CHECK(ps_ui_m3_nav_layout(nav) == PS_UI_M3_NAV_BAR);
    lv_display_set_resolution(display, 320, 480);
    lv_obj_set_size(nav, 320, 480);
    lv_obj_update_layout(nav);
    PS_CHECK(ps_ui_m3_nav_layout(nav) == PS_UI_M3_NAV_RAIL);
    PS_CHECK(!lv_obj_is_clickable(ring));
    PS_CHECK(!lv_obj_is_clickable(lv_obj_get_child(ring, 0)));
    ps_ui_m3_ring_set_value(ring, 42);
    PS_CHECK(ps_ui_m3_ring_value(ring) == 42);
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
    PS_CHECK(ps_ui_m3_overlay_create(NULL, PS_UI_M3_ROLE_SURFACE_CONTAINER, PS_UI_M3_SHAPE_MD,
                                     LV_OPA_80) == NULL);
    lv_obj_t *pill = ps_ui_m3_overlay_pill_create(screen);
    lv_obj_t *scrim = ps_ui_m3_overlay_scrim_create(screen);
    lv_obj_t *custom = ps_ui_m3_overlay_create(screen, PS_UI_M3_ROLE_SURFACE_CONTAINER,
                                               PS_UI_M3_SHAPE_LG, LV_OPA_70);
    PS_CHECK(pill != NULL && scrim != NULL && custom != NULL);
    PS_CHECK(lv_obj_get_parent(pill) == screen);
    PS_CHECK(!lv_obj_is_clickable(pill));
    PS_CHECK(lv_obj_get_style_radius(pill, LV_PART_MAIN) == LV_RADIUS_CIRCLE);
    PS_CHECK(lv_obj_get_style_radius(scrim, LV_PART_MAIN) ==
             ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_MD));
    PS_CHECK(lv_obj_get_style_radius(custom, LV_PART_MAIN) ==
             ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_LG));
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
    ps_ui_m3_graph_series_t *a;
    ps_ui_m3_graph_series_t *b;
    PS_CHECK(display != NULL);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    screen = lv_obj_create(NULL);
    PS_CHECK(screen != NULL);
    graph = ps_ui_m3_temp_graph_create(screen, 20, 230);
    PS_CHECK(graph != NULL);
    a = ps_ui_m3_graph_add_series_rgb(graph, ps_ui_m3_series_rgb(PS_UI_M3_SERIES_T0));
    b = ps_ui_m3_graph_add_series_rgb(graph, ps_ui_m3_series_rgb(PS_UI_M3_SERIES_BED));
    PS_CHECK(a != NULL && b != NULL);
    PS_CHECK(ps_ui_m3_graph_visible_count(graph) == 2);
    ps_ui_m3_graph_set_series_visible(a, false);
    PS_CHECK(!ps_ui_m3_graph_series_visible(a));
    PS_CHECK(ps_ui_m3_graph_series_visible(b));
    PS_CHECK(ps_ui_m3_graph_visible_count(graph) == 1);
    ps_ui_m3_graph_set_series_visible(a, true);
    PS_CHECK(ps_ui_m3_graph_visible_count(graph) == 2);
    PS_CHECK(ps_ui_m3_series_rgb(PS_UI_M3_SERIES_T0) == 0xEF4444u);
    PS_CHECK(ps_ui_m3_series_rgb(PS_UI_M3_SERIES_BED) == 0x38BDF8u);

    /* Auto-range snaps grid ticks to nice intervals from {5, 10, 20, 50}. */
    ps_ui_m3_temp_graph_set_auto(graph, true);
    PS_CHECK(strcmp(graph_grid_text(graph, 1), "100") == 0);
    ps_ui_m3_graph_push_series(a, 203);
    PS_CHECK(strcmp(graph_grid_text(graph, 0), "220") == 0);
    PS_CHECK(strcmp(graph_grid_text(graph, 1), "210") == 0);
    PS_CHECK(strcmp(graph_grid_text(graph, 2), "200") == 0);
    PS_CHECK(strcmp(graph_grid_text(graph, 3), "190") == 0);
    ps_ui_m3_graph_push_series(a, 251);
    PS_CHECK(strcmp(graph_grid_text(graph, 0), "300") == 0);
    PS_CHECK(strcmp(graph_grid_text(graph, 1), "250") == 0);
    PS_CHECK(strcmp(graph_grid_text(graph, 2), "200") == 0);
    PS_CHECK(strcmp(graph_grid_text(graph, 3), "150") == 0);

    dial = ps_ui_m3_temp_dial_create(screen, 0, 300);
    PS_CHECK(dial != NULL);
    ps_ui_m3_temp_dial_set_value(dial, 205);
    PS_CHECK(ps_ui_m3_temp_dial_get_value(dial) == 205);
    PS_CHECK(ps_ui_m3_temp_dial_step(dial, 10) == 215);
    PS_CHECK(ps_ui_m3_temp_dial_step(dial, 200) == 300);
    PS_CHECK(ps_ui_m3_temp_dial_step(dial, -400) == 0);
    ps_ui_m3_temp_dial_set_value(dial, 999);
    PS_CHECK(ps_ui_m3_temp_dial_get_value(dial) == 300);
    lv_obj_delete(screen);
    lv_display_delete(display);
}

void test_ps_ui_m3_expressive(void);

int main(void) {
    lv_init();
    check_mode(PS_UI_PALETTE_DEFAULT_SEED, PS_UI_M3_MODE_DARK);
    check_mode(PS_UI_PALETTE_DEFAULT_SEED, PS_UI_M3_MODE_LIGHT);
    check_mode(0x6750A4, PS_UI_M3_MODE_DARK);
    check_mode(0x6750A4, PS_UI_M3_MODE_LIGHT);
    check_scale();

    PS_CHECK(ps_ui_m3_space(0) == 0);
    PS_CHECK(ps_ui_m3_space(4) == 16);
    PS_CHECK(ps_ui_m3_space(-2) == -8);
    PS_CHECK(ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_NONE) == 0);
    PS_CHECK(ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_MD) == 12);
    PS_CHECK(ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_FULL) == LV_RADIUS_CIRCLE);
    PS_CHECK(ps_ui_m3_shape_radius((ps_ui_m3_shape_t)-3) == 12);

    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_OFF);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) == 0);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_ESSENTIAL);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) == 150);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_EXPRESSIVE);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) == 220);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_EFFECTS, 200) == 200);
    PS_CHECK(ps_ui_m3_motion_get_speed() == 100);
    ps_ui_m3_motion_set_speed(150);
    PS_CHECK(ps_ui_m3_motion_get_speed() == 150);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) == 146);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_EFFECTS, 200) == 133);
    ps_ui_m3_motion_set_speed(70);
    PS_CHECK(ps_ui_m3_motion_get_speed() == 70);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) == 314);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_EFFECTS, 200) == 285);
    ps_ui_m3_motion_set_speed(10);
    PS_CHECK(ps_ui_m3_motion_get_speed() == 50);
    ps_ui_m3_motion_set_speed(999);
    PS_CHECK(ps_ui_m3_motion_get_speed() == 200);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_OFF);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) == 0);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_EXPRESSIVE);
    ps_ui_m3_motion_set_speed(100);
    PS_CHECK(ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) == 220);
    const bool tier_suspends = ps_tier_current()->tier <= PS_TIER_ECO;
    ps_ui_m3_set_frozen(false);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_EXPRESSIVE);
    PS_CHECK(ps_ui_m3_motion_suspended() == tier_suspends);
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_OFF);
    PS_CHECK(ps_ui_m3_motion_suspended());
    ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_EXPRESSIVE);
    PS_CHECK(ps_ui_m3_motion_suspended() == tier_suspends);
    ps_ui_m3_set_frozen(true);
    PS_CHECK(ps_ui_m3_motion_suspended());
    ps_ui_m3_set_frozen(false);
    PS_CHECK(ps_ui_m3_motion_suspended() == tier_suspends);
    check_nav_click();
    check_nav_adaptive_and_ring();
    check_overlay();
    check_graph_dial();
    test_ps_ui_m3_interactions();
    test_ps_ui_m3_expressive();

    return ps_test_report("ui_m3");
}
