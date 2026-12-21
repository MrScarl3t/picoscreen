/*
 * Purpose: Shared Dev screen card helpers and the impact-card builder declaration.
 * Ownership: Helpers create children under the caller's parent; no state retained.
 * Threading: Single UI thread only; callbacks notify settings and queue async refresh.
 * Lifetime: Returned widgets and card parts borrow the parent LVGL tree.
 * Related: ui/screens/ps_dev.c, ui/screens/ps_dev_cards.c
 */
#ifndef PS_DEV_INT_H
#define PS_DEV_INT_H

#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

/* Appends the 11 Dev impact-control cards to `parent` using ctx->model values. */
void ps_dev_build_cards(lv_obj_t *parent, const ps_ui_ctx *ctx);

/* Full-width standard card with a content-height body; padded to the 4 px grid. */
static inline ps_card_parts ps_dev_card_new(lv_obj_t *parent) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
    if (card.body)
        lv_obj_set_height(card.body, LV_SIZE_CONTENT);
    ps_ui_pad(card.card, m3e_space(2), m3e_space(1), 0);
    return card;
}

/* Bold 12 px card heading wrapped to the body width. */
static inline void ps_dev_heading(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_label(body, text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
}

/* Muted 10 px wrapping description/help text. */
static inline void ps_dev_note(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_label(body, text, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, &lv_font_montserrat_10);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
}

#endif /* PS_DEV_INT_H */
