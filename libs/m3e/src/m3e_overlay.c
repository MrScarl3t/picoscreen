/*
 * Purpose: builds non-interactive translucent overlays, capsule pills, and scrims.
 * Ownership: created objects are children of the caller's LVGL parent tree.
 * Thread/reentrancy: single UI thread only; LVGL object helpers are not reentrant.
 * Allocation/lifetime: LVGL-owned dynamic objects; no module heap state.
 * Related: m3e/m3e_overlay.h, m3e_tokens.h.
 */
#include "m3e/m3e_overlay.h"

#include "m3e/m3e_tokens.h"

lv_obj_t *m3e_overlay_create(lv_obj_t *parent, m3e_role_t bg_role, m3e_shape_t shape,
                             lv_opa_t opacity) {
    if (!parent)
        return NULL;
    lv_obj_t *obj = lv_obj_create(parent);
    if (!obj)
        return NULL;
    int32_t gap = m3e_space(1);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_event_bubble(obj, true);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(obj, gap, 0);
    lv_obj_set_style_pad_row(obj, gap, 0);
    lv_obj_set_style_pad_column(obj, gap, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    m3e_style_apply_fill(obj, bg_role);
    lv_obj_set_style_bg_opa(obj, opacity, 0);
    lv_obj_set_style_radius(obj, m3e_shape_radius(shape), 0);
    return obj;
}

lv_obj_t *m3e_overlay_pill_create(lv_obj_t *parent) {
    return m3e_overlay_create(parent, M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_SHAPE_FULL, LV_OPA_80);
}

lv_obj_t *m3e_overlay_scrim_create(lv_obj_t *parent) {
    return m3e_overlay_create(parent, M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_SHAPE_MD, LV_OPA_80);
}
