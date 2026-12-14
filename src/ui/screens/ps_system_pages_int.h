/*
 * Purpose: Shared subpage building blocks (card, info row, action, note) for System pages.
 * Ownership: Helpers create children of the caller's parent; caller owns the tree.
 * Threading: Single UI thread only; no shared state.
 * Lifetime: Returned objects are borrowed LVGL children; no heap.
 * Related: ui/screens/ps_system_pages.c, ps_system_display.c, ps_system_pages_info.c
 */
#ifndef PS_SYSTEM_PAGES_INT_H
#define PS_SYSTEM_PAGES_INT_H

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

/* Informational subpages that live in ps_system_pages_info.c. */
void ps_system_build_updates_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_system_build_about_page(lv_obj_t *parent, const ps_ui_ctx *ctx);

/* Full-width content-height standard card with a content-height body slot. */
static inline ps_card_parts ps_sys_card(lv_obj_t *parent) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
    if (card.body)
        lv_obj_set_height(card.body, LV_SIZE_CONTENT);
    ps_ui_pad(card.card, 2, 1, 0);
    return card;
}

/* Label/value row; the value ellipsises instead of wrapping. */
static inline void ps_sys_info(lv_obj_t *body, const char *label, const char *value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *left = ps_ui_label(row, label, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(left);
    lv_obj_t *right = ps_ui_label(row, value, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(right, LV_PCT(58));
    lv_label_set_long_mode(right, LV_LABEL_LONG_DOT);
}

/* Full-width 34 px action button with a 42 px effective touch target. */
static inline lv_obj_t *ps_sys_action(lv_obj_t *body, const char *label, lv_event_cb_t cb,
                                      void *data, m3e_button_variant_t variant) {
    lv_obj_t *button = m3e_button_create(body, label, variant);
    lv_obj_set_width(button, LV_PCT(100));
    lv_obj_set_height(button, 34);
    ps_ui_dense(button);
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

/* Wrapping 10 px explanatory note in the muted role. */
static inline void ps_sys_note(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_caption(body, text, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(label, &lv_font_montserrat_10);
}

#endif /* PS_SYSTEM_PAGES_INT_H */
