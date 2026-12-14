/*
 * Purpose: Shared modal chrome: width clamp, compact metrics and scroll fallback.
 * Ownership: Owns no state; callers own the returned dialog subtree.
 * Threading: Single UI thread only.
 * Lifetime: Borrowed LVGL objects; self-delete with their scrim.
 * Related: ui/screens/ps_modal_temp.c, ps_modal_print.c, ps_modals_actions.c
 */
#include "ui/screens/ps_modals.h"

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_util.h"

lv_obj_t *ps_modal_open(lv_obj_t *parent, const char *title) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent)
        return NULL;
    lv_obj_t *dialog = m3e_modal_create(parent, title);
    if (!dialog)
        return NULL;
    int32_t width = lv_obj_get_width(parent) * 92 / 100;
    if (width > 440)
        width = 440;
    if (width < 280)
        width = 280;
    if (width > lv_obj_get_width(parent) - 8)
        width = lv_obj_get_width(parent) - 8;
    lv_obj_set_width(dialog, width);
    int32_t pad = m3e_tokens_compact() ? 8 : 12;
    ps_ui_pad(dialog, pad, m3e_space(2), m3e_space(2));
    return dialog;
}

void ps_modal_finish(lv_obj_t *dialog) {
    if (!dialog)
        return;
    lv_obj_t *scrim = lv_obj_get_parent(dialog);
    if (!scrim)
        return;
    lv_obj_update_layout(scrim);
    int32_t available = lv_obj_get_height(scrim) - m3e_space(4) * 2;
    if (available < 120)
        available = lv_obj_get_height(scrim);
    if (lv_obj_get_height(dialog) <= available)
        return;
    lv_obj_set_height(dialog, available);
    lv_obj_t *body = m3e_modal_body(dialog);
    if (!body)
        return;
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
}

lv_obj_t *ps_modal_footer_button(lv_obj_t *dialog, const char *label,
                                 m3e_button_variant_t variant) {
    lv_obj_t *footer = m3e_modal_footer(dialog);
    if (!footer)
        return NULL;
    lv_obj_t *button = m3e_button_create(footer, label, variant);
    if (!button)
        return NULL;
    int32_t height = m3e_tokens_compact() ? 32 : 44;
    ps_ui_dense(button);
    lv_obj_set_height(button, height);
    /* Footer buttons keep their own text width; callers may grow one of them. */
    lv_obj_set_width(button, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(button, 0);
    return button;
}
