/*
 * Purpose: a temperature chart legend pill using the chart's exact series RGB.
 * Ownership: caller owns the parent and callback context.
 * Thread/reentrancy: single LVGL thread only.
 * Allocation/lifetime: only LVGL objects, with no external state.
 * Related: m3e_viz.h, m3e_tokens.
 */
#include "m3e/m3e_viz.h"

#include "m3e/m3e_tokens.h"

lv_obj_t *m3e_series_legend_create(lv_obj_t *parent, m3e_series_t series, const char *label) {
    lv_color_t color = lv_color_hex(m3e_series_rgb(series));
    lv_color_t surface = m3e_color(M3E_ROLE_SURFACE_LOW);
    lv_obj_t *pill = lv_button_create(parent);
    lv_obj_set_scrollable(pill, false);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, m3e_scale_px(20));
    lv_obj_set_ext_click_area(pill, m3e_scale_px(14));
    lv_obj_set_style_min_height(pill, 0, 0);
    lv_obj_set_style_min_width(pill, 0, 0);
    lv_obj_set_style_shadow_width(pill, 0, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(pill, lv_color_mix(color, surface, LV_OPA_10), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pill, 1, 0);
    lv_obj_set_style_border_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(pill, lv_color_mix(color, surface, LV_OPA_40), 0);
    lv_obj_set_style_pad_hor(pill, m3e_scale_px(6), 0);
    lv_obj_set_style_pad_ver(pill, 0, 0);
    lv_obj_set_style_pad_column(pill, m3e_scale_px(3), 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *dot = lv_obj_create(pill);
    lv_obj_remove_style_all(dot);
    lv_obj_set_clickable(dot, false);
    lv_obj_set_scrollable(dot, false);
    lv_obj_set_size(dot, m3e_scale_px(6), m3e_scale_px(6));
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, color, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);

    lv_obj_t *text = m3e_label_create(pill, label, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
    lv_obj_set_clickable(text, false);
    return pill;
}

lv_obj_t *m3e_series_legend_label(lv_obj_t *pill) {
    return pill ? lv_obj_get_child(pill, 1) : NULL;
}
