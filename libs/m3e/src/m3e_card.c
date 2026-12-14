/*
 * Purpose: builds card surfaces and their header/body/footer slot containers.
 * Ownership: objects belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL-owned; no module state.
 * Related: m3e_tokens.
 */
#include "m3e/m3e_card.h"

#include "m3e/m3e_tokens.h"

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
    lv_obj_set_style_pad_all(card, m3e_space(4), 0);
    lv_obj_set_style_pad_row(card, m3e_space(2), 0);
    /* Every surface carries a 1 px outline-variant hairline and a 16 px
     * (compact 12 px) M3 Expressive corner. The shape style is applied last so
     * the outline style's own radius never wins. */
    if (variant == M3E_CARD_OUTLINED) {
        m3e_style_apply_bg(card, M3E_ROLE_SURFACE);
    } else if (variant == M3E_CARD_ELEVATED) {
        m3e_style_apply_bg(card, M3E_ROLE_SURFACE_CONTAINER_HIGH);
        lv_obj_set_style_shadow_width(card, 12, 0);
        lv_obj_set_style_shadow_opa(card, LV_OPA_20, 0);
        lv_obj_set_style_shadow_offset_y(card, 2, 0);
        lv_obj_set_style_shadow_color(card, m3e_color(M3E_ROLE_SHADOW), 0);
    } else {
        m3e_style_apply_bg(card, M3E_ROLE_SURFACE_CONTAINER);
    }
    if (variant != M3E_CARD_ELEVATED)
        lv_obj_set_style_shadow_width(card, 0, 0);
    m3e_style_apply_outline(card, M3E_ROLE_OUTLINE_VARIANT);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, m3e_color(M3E_ROLE_OUTLINE_VARIANT), 0);
    lv_obj_set_style_radius(card, m3e_shape_card_radius(), 0);
    slot_create(card, LV_SIZE_CONTENT, false);
    slot_create(card, LV_SIZE_CONTENT, true);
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
