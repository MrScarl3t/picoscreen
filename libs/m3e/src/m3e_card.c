/*
 * Purpose: builds card surfaces and their header/body/footer slot containers.
 * Ownership: objects belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL-owned; no module state.
 * Related: m3e_tokens.
 */
#include "m3e/m3e_card.h"

#include "m3e/m3e_tokens.h"

void m3e_allow_child_shadows(lv_obj_t *obj, int32_t ext_px) {
    lv_obj_set_overflow_visible(obj, true);
    lv_obj_set_ext_draw_size(obj, ext_px);
    lv_obj_refresh_ext_draw_size(obj);
}

static lv_obj_t *slot_create(lv_obj_t *card, int32_t height, bool grow) {
    lv_obj_t *slot = lv_obj_create(card);
    lv_obj_set_scrollable(slot, false);
    lv_obj_set_width(slot, LV_PCT(100));
    lv_obj_set_height(slot, height);
    lv_obj_set_style_bg_opa(slot, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(slot, 0, 0);
    lv_obj_set_style_pad_all(slot, 0, 0);
    lv_obj_set_flex_flow(slot, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(slot, m3e_space(1), 0);
    if (grow)
        lv_obj_set_flex_grow(slot, 1);
    return slot;
}

lv_obj_t *m3e_card_create(lv_obj_t *parent, m3e_card_variant_t variant) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_scrollable(card, false);
    lv_obj_set_size(card, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(card, m3e_space(m3e_tokens_compact() ? 2 : 3), 0);
    lv_obj_set_style_pad_row(card, m3e_space(2), 0);
    /* Tonal surfaces use the shared card corner radius. */
    if (variant == M3E_CARD_OUTLINED) {
        m3e_style_apply_bg(card, M3E_ROLE_SURFACE);
    } else if (variant == M3E_CARD_ELEVATED) {
        m3e_style_apply_bg(card, M3E_ROLE_SURFACE_CONTAINER_HIGH);
        lv_obj_set_style_shadow_width(card, m3e_scale_px(16), 0);
        lv_obj_set_style_shadow_opa(card, LV_OPA_20, 0);
        lv_obj_set_style_shadow_offset_y(card, m3e_scale_px(4), 0);
        lv_obj_set_style_shadow_color(card, m3e_color(M3E_ROLE_SHADOW), 0);
    } else {
        m3e_style_apply_bg(card, M3E_ROLE_SURFACE_CONTAINER);
    }
    if (variant != M3E_CARD_ELEVATED)
        lv_obj_set_style_shadow_width(card, 0, 0);
    if (variant == M3E_CARD_OUTLINED) {
        m3e_style_apply_outline(card, M3E_ROLE_OUTLINE_VARIANT);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(card, m3e_color(M3E_ROLE_OUTLINE_VARIANT), 0);
    } else {
        lv_obj_set_style_border_width(card, 0, 0);
    }
    lv_obj_set_style_radius(card, m3e_scale_px(m3e_tokens_compact() ? 18 : 22), 0);
    lv_obj_set_style_clip_corner(card, false, 0);
    slot_create(card, LV_SIZE_CONTENT, false);
    lv_obj_t *body = slot_create(card, LV_SIZE_CONTENT, true);
    m3e_allow_child_shadows(body, m3e_scale_px(18));
    slot_create(card, LV_SIZE_CONTENT, false);
    return card;
}

lv_obj_t *m3e_card_header(lv_obj_t *card) {
    return card ? lv_obj_get_child(card, 0) : NULL;
}

lv_obj_t *m3e_card_body(lv_obj_t *card) {
    return card ? lv_obj_get_child(card, 1) : NULL;
}

lv_obj_t *m3e_card_footer(lv_obj_t *card) {
    return card ? lv_obj_get_child(card, 2) : NULL;
}

lv_obj_t *m3e_card_set_title(lv_obj_t *card, const char *title) {
    lv_obj_t *header = m3e_card_header(card);
    if (!header)
        return NULL;
    lv_obj_t *label = lv_obj_get_child(header, 0);
    if (label) {
        lv_label_set_text(label, title ? title : "");
        return label;
    }
    return m3e_label_create(header, title, M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
}

lv_obj_t *m3e_rainbow_pill_create(lv_obj_t *parent, int32_t width, int32_t height) {
    static const uint8_t bands[7][3] = {
        {239, 68, 68}, {245, 158, 11}, {234, 179, 8},  {34, 197, 94},
        {6, 182, 212}, {59, 130, 246}, {139, 92, 246},
    };
    lv_obj_t *pill = lv_obj_create(parent);
    if (!pill)
        return NULL;
    lv_obj_set_size(pill, width, height);
    lv_obj_set_scrollable(pill, false);
    lv_obj_set_clickable(pill, false);
    lv_obj_set_style_bg_opa(pill, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pill, 0, 0);
    lv_obj_set_style_pad_all(pill, 0, 0);
    lv_obj_set_style_pad_row(pill, 0, 0);
    lv_obj_set_style_pad_column(pill, 0, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(pill, true, 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    for (int i = 0; i < 7; i++) {
        int32_t x0 = (width * i) / 7;
        int32_t x1 = (width * (i + 1)) / 7;
        int32_t band_w = x1 - x0;
        if (band_w < 1)
            band_w = 1;
        lv_obj_t *band = lv_obj_create(pill);
        if (!band)
            continue;
        lv_obj_set_scrollable(band, false);
        lv_obj_set_clickable(band, false);
        lv_obj_set_size(band, band_w, height);
        lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(band, lv_color_make(bands[i][0], bands[i][1], bands[i][2]), 0);
        lv_obj_set_style_bg_grad_opa(band, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(band, 0, 0);
        lv_obj_set_style_outline_width(band, 0, 0);
        lv_obj_set_style_shadow_width(band, 0, 0);
        lv_obj_set_style_pad_all(band, 0, 0);
        lv_obj_set_style_radius(band, 0, 0);
    }
    return pill;
}

void m3e_style_apply_bg(lv_obj_t *obj, m3e_role_t role) {
    for (int i = 0; i < M3E_ROLE_COUNT; i++)
        lv_obj_remove_style(obj, m3e_bg_style((m3e_role_t)i), 0);
    lv_obj_add_style(obj, m3e_bg_style(role), 0);
}

void m3e_style_apply_fg(lv_obj_t *obj, m3e_role_t role) {
    for (int i = 0; i < M3E_ROLE_COUNT; i++)
        lv_obj_remove_style(obj, m3e_fg_style((m3e_role_t)i), 0);
    lv_obj_add_style(obj, m3e_fg_style(role), 0);
}

void m3e_style_apply_outline(lv_obj_t *obj, m3e_role_t role) {
    for (int i = 0; i < M3E_ROLE_COUNT; i++)
        lv_obj_remove_style(obj, m3e_outline_style((m3e_role_t)i), 0);
    lv_obj_add_style(obj, m3e_outline_style(role), 0);
}

void m3e_style_apply_shape(lv_obj_t *obj, m3e_shape_t shape) {
    lv_obj_add_style(obj, m3e_shape_style(shape), 0);
}

void m3e_style_apply_text(lv_obj_t *obj, m3e_text_role_t text_role, m3e_role_t color_role) {
    lv_obj_add_style(obj, m3e_text_style(text_role), 0);
    lv_obj_add_style(obj, m3e_fg_style(color_role), 0);
}

lv_obj_t *m3e_label_create(lv_obj_t *parent, const char *text, m3e_text_role_t text_role,
                           m3e_role_t color_role) {
    lv_obj_t *label = lv_label_create(parent);
    m3e_style_apply_text(label, text_role, color_role);
    lv_label_set_text(label, text ? text : "");
    return label;
}
