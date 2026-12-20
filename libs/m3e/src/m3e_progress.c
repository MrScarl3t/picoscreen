/*
 * Purpose: builds ring and bar indicators with Material 3 token colours.
 * Ownership: objects belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL-owned; percentage labels are child widgets.
 * Related: m3e_tokens.
 */
#include "m3e/m3e_progress.h"

#include <stdio.h>

#include "m3e/m3e_tokens.h"

lv_obj_t *m3e_ring_create(lv_obj_t *parent, int32_t size) {
    if (size < 56)
        size = 56;
    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_clickable(root, false);
    lv_obj_set_scrollable(root, false);
    lv_obj_set_size(root, size, size);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);

    lv_obj_t *arc = lv_arc_create(root);
    lv_obj_set_clickable(arc, false);
    lv_obj_set_size(arc, size, size);
    lv_obj_center(arc);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_set_style_pad_all(arc, 0, 0);
    lv_obj_set_style_arc_width(arc, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, m3e_color(M3E_ROLE_OUTLINE_VARIANT), LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, m3e_color(M3E_ROLE_PRIMARY), LV_PART_INDICATOR);
    lv_arc_set_rotation(arc, 0);
    lv_arc_set_bg_angles(arc, 0, 359);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);

    lv_obj_t *label = m3e_label_create(root, "0%", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_obj_center(label);
    return root;
}

void m3e_ring_bind_value(lv_obj_t *ring, lv_subject_t *subject) {
    if (!ring || !subject)
        return;
    lv_obj_t *arc = lv_obj_get_child(ring, 0);
    lv_obj_t *label = lv_obj_get_child(ring, 1);
    if (arc)
        lv_arc_bind_value(arc, subject);
    if (label)
        lv_label_bind_text(label, subject, "%d%%");
}

void m3e_ring_set_value(lv_obj_t *ring, int32_t percent) {
    if (!ring)
        return;
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    lv_obj_t *arc = lv_obj_get_child(ring, 0);
    lv_obj_t *label = lv_obj_get_child(ring, 1);
    if (arc)
        lv_arc_set_value(arc, percent);
    if (label) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%d%%", (int)percent);
        lv_label_set_text(label, buf);
    }
}

int32_t m3e_ring_value(const lv_obj_t *ring) {
    lv_obj_t *arc = ring ? lv_obj_get_child((lv_obj_t *)ring, 0) : NULL;
    return arc ? lv_arc_get_value(arc) : 0;
}

lv_obj_t *m3e_bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = lv_bar_create(parent);
    lv_obj_set_scrollable(bar, false);
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_height(bar, 10);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_add_style(bar, m3e_bg_style(M3E_ROLE_SURFACE_CONTAINER_HIGH), LV_PART_MAIN);
    lv_obj_add_style(bar, m3e_bg_style(M3E_ROLE_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, 0, LV_ANIM_OFF);
    return bar;
}

void m3e_bar_set_value(lv_obj_t *bar, int32_t percent) {
    if (!bar)
        return;
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    lv_bar_set_value(bar, percent, LV_ANIM_OFF);
}

int32_t m3e_bar_value(const lv_obj_t *bar) {
    return bar ? lv_bar_get_value((lv_obj_t *)bar) : 0;
}
