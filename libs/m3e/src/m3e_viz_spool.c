/*
 * Purpose: spool-fill ring with a 270-degree filament-coloured indicator and percentage label.
 * Ownership: returned widget and its children belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL-owned objects; no module state.
 * Related: m3e_tokens, m3e_progress.
 */
#include "m3e/m3e_viz.h"

#include <stdio.h>

#include "m3e/m3e_tokens.h"

static void apply_indicator_color(lv_obj_t *arc, uint32_t rgb) {
    lv_color_t color = lv_color_make((uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb);
    lv_obj_set_style_arc_color(arc, color, LV_PART_INDICATOR);
}

lv_obj_t *m3e_spool_ring_create(lv_obj_t *parent, int32_t size) {
    if (size < 48)
        size = 48;

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_scrollable(root, false);
    lv_obj_set_clickable(root, false);
    lv_obj_set_size(root, size, size);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    lv_obj_t *arc = lv_arc_create(root);
    lv_obj_set_size(arc, size, size);
    lv_obj_center(arc);
    lv_obj_set_clickable(arc, false);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_border_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(arc, 0, LV_PART_KNOB);
    lv_obj_set_style_shadow_width(arc, 0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(arc, 0, 0);
    lv_obj_set_style_arc_width(arc, size / 9, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, size / 9, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, m3e_color(M3E_ROLE_SURFACE_CONTAINER_HIGH), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, m3e_color(M3E_ROLE_PRIMARY), LV_PART_INDICATOR);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, 0, 270);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);

    lv_obj_t *disc = lv_obj_create(root);
    lv_obj_set_scrollable(disc, false);
    lv_obj_set_clickable(disc, false);
    lv_obj_set_size(disc, size * 7 / 10, size * 7 / 10);
    lv_obj_center(disc);
    m3e_style_apply_bg(disc, M3E_ROLE_SURFACE_CONTAINER);
    lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(disc, 0, 0);
    lv_obj_set_style_pad_all(disc, 0, 0);

    lv_obj_t *label = m3e_label_create(root, "0%", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_obj_set_clickable(label, false);
    int32_t size_dp = m3e_panel_dp(size);
    const lv_font_t *font = size_dp >= 110 ? &lv_font_montserrat_24
                            : size_dp < 72 ? &lv_font_montserrat_14
                                           : &lv_font_montserrat_20;
    lv_obj_set_style_text_font(label, m3e_font_resolve(font), 0);
    lv_obj_center(label);
    return root;
}

void m3e_spool_ring_set_value(lv_obj_t *spool, int32_t percent) {
    if (!spool)
        return;
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    lv_obj_t *arc = lv_obj_get_child(spool, 0);
    lv_obj_t *label = lv_obj_get_child(spool, 2);
    if (arc)
        lv_arc_set_value(arc, percent);
    if (label) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d%%", (int)percent);
        lv_label_set_text(label, buf);
    }
}

void m3e_spool_ring_set_color(lv_obj_t *spool, uint32_t rgb) {
    if (!spool)
        return;
    lv_obj_t *arc = lv_obj_get_child(spool, 0);
    if (arc)
        apply_indicator_color(arc, rgb);
}
