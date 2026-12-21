/*
 * Purpose: Material 3 in-card floating toolbar and paired action button.
 * Ownership: caller owns the parent tree and callback context.
 * Thread/reentrancy: single LVGL thread only.
 * Allocation/lifetime: no state beyond the objects and their event descriptors.
 * Related: m3e_button.h, m3e_card, m3e_tokens.
 */
#include "m3e/m3e_button.h"

#include "m3e/m3e_card.h"
#include "m3e/m3e_tokens.h"

static void elevation(lv_obj_t *obj) {
    lv_obj_set_style_shadow_color(obj, m3e_color(M3E_ROLE_SHADOW), 0);
    lv_obj_set_style_shadow_width(obj, m3e_scale_px(12), 0);
    lv_obj_set_style_shadow_offset_y(obj, m3e_scale_px(3), 0);
    lv_obj_set_style_shadow_spread(obj, 0, 0);
    lv_obj_set_style_shadow_opa(obj, m3e_tokens_mode() == M3E_MODE_DARK ? LV_OPA_60 : LV_OPA_30, 0);
}

static lv_obj_t *row(lv_obj_t *parent) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return obj;
}

static lv_obj_t *button(lv_obj_t *parent, const m3e_toolbar_action_t *action, bool fab) {
    m3e_button_variant_t variant = fab                  ? M3E_BUTTON_FILLED
                                   : action->emphasized ? M3E_BUTTON_TONAL
                                                        : M3E_BUTTON_TEXT;
    lv_obj_t *button = m3e_button_create(parent, action->icon, variant);
    int32_t size = m3e_scale_px(fab ? 44 : 34);
    lv_obj_set_size(button, size, size);
    lv_obj_set_style_min_height(button, 0, 0);
    lv_obj_set_style_min_width(button, 0, 0);
    lv_obj_set_style_pad_all(button, 0, 0);
    lv_obj_set_style_radius(button, m3e_scale_px(fab ? 14 : 17), 0);
    lv_obj_set_ext_click_area(button, m3e_scale_px(fab ? 2 : 7));
    lv_obj_set_state(button, LV_STATE_DISABLED, action->disabled);
    if (action->clicked)
        lv_obj_add_event_cb(button, action->clicked, LV_EVENT_CLICKED, action->user_data);
    if (fab)
        elevation(button);
    return button;
}

lv_obj_t *m3e_floating_toolbar_create(lv_obj_t *parent, const m3e_toolbar_action_t *actions,
                                      uint32_t count, const m3e_toolbar_action_t *fab) {
    lv_obj_t *outer = row(parent);
    lv_obj_set_size(outer, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_column(outer, m3e_scale_px(10), 0);
    m3e_allow_child_shadows(outer, m3e_scale_px(18));

    lv_obj_t *bar = row(outer);
    lv_obj_set_size(bar, LV_SIZE_CONTENT, m3e_scale_px(44));
    bool dark = m3e_tokens_mode() == M3E_MODE_DARK;
    m3e_style_apply_fill(bar, dark ? M3E_ROLE_SURFACE_CONTAINER_HIGH : M3E_ROLE_SURFACE);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(bar, dark ? 1 : 0, 0);
    lv_obj_set_style_border_color(bar, m3e_color(M3E_ROLE_OUTLINE_VARIANT), 0);
    lv_obj_set_style_border_opa(bar, LV_OPA_40, 0);
    lv_obj_set_style_pad_hor(bar, m3e_scale_px(8), 0);
    lv_obj_set_style_pad_column(bar, m3e_scale_px(6), 0);
    elevation(bar);
    for (uint32_t i = 0; i < count; ++i)
        button(bar, &actions[i], false);
    if (fab)
        button(outer, fab, true);
    return outer;
}
