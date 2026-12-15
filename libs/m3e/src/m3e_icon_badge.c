/*
 * Purpose: builds non-interactive tonal icon badges used by home and system tiles.
 * Ownership: objects belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL-owned; no module state.
 * Related: m3e/m3e_icon_badge.h, m3e_tokens, m3e_icon.
 */
#include "m3e/m3e_icon_badge.h"

#include "m3e/m3e_tokens.h"

static const lv_font_t *glyph_font(int32_t size) {
    if (size >= 34)
        return &lv_font_montserrat_16;
    if (size >= 26)
        return &lv_font_montserrat_14;
    return &lv_font_montserrat_12;
}

/* Badges are pure decoration: they must never swallow the tile's tap. */
static lv_obj_t *badge_base(lv_obj_t *parent, int32_t size) {
    if (!parent)
        return NULL;
    lv_obj_t *badge = lv_obj_create(parent);
    lv_obj_set_scrollable(badge, false);
    lv_obj_set_clickable(badge, false);
    lv_obj_set_event_bubble(badge, true);
    lv_obj_set_size(badge, size, size);
    lv_obj_set_flex_flow(badge, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(badge, 0, 0);
    lv_obj_set_style_border_width(badge, 0, 0);
    lv_obj_set_style_bg_color(badge, m3e_color(M3E_ROLE_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
    return badge;
}

lv_obj_t *m3e_icon_badge_create(lv_obj_t *parent, int32_t size) {
    return badge_base(parent, size);
}

lv_obj_t *m3e_icon_badge_glyph(lv_obj_t *parent, const char *symbol, int32_t size) {
    lv_obj_t *badge = badge_base(parent, size);
    if (!badge || !symbol)
        return badge;
    lv_obj_t *label = lv_label_create(badge);
    lv_label_set_text(label, symbol);
    lv_obj_set_style_text_color(label, m3e_color(M3E_ROLE_ON_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_text_font(label, m3e_font_resolve(glyph_font(size)), 0);
    lv_obj_set_clickable(label, false);
    lv_obj_set_event_bubble(label, true);
    return badge;
}

lv_obj_t *m3e_icon_badge_icon(lv_obj_t *parent, m3e_icon_id_t icon, int32_t size) {
    lv_obj_t *badge = badge_base(parent, size);
    if (!badge || icon == M3E_ICON_NONE)
        return badge;
    int32_t inner = size - 12;
    if (inner < 12)
        inner = 12;
    lv_obj_t *glyph = m3e_icon_create(badge, icon, inner, M3E_ROLE_ON_PRIMARY_CONTAINER);
    if (glyph) {
        lv_obj_set_clickable(glyph, false);
        lv_obj_set_event_bubble(glyph, true);
    }
    return badge;
}

lv_obj_t *m3e_icon_badge_swatch(lv_obj_t *parent, uint32_t rgb, int32_t size) {
    lv_obj_t *badge = badge_base(parent, size);
    if (!badge)
        return NULL;
    lv_color_t color;
    color.red = (uint8_t)((rgb >> 16) & 0xFFu);
    color.green = (uint8_t)((rgb >> 8) & 0xFFu);
    color.blue = (uint8_t)(rgb & 0xFFu);
    lv_obj_set_style_bg_color(badge, color, 0);
    return badge;
}

void m3e_icon_badge_set_shape(lv_obj_t *badge, m3e_badge_shape_t shape) {
    if (!badge)
        return;
    int32_t size = lv_obj_get_width(badge);
    if (shape == M3E_BADGE_CIRCLE || size <= 0) {
        lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
        return;
    }
    lv_obj_set_style_radius(badge, size * 44 / 100, 0);
}
