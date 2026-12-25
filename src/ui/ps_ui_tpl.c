/*
 * Purpose: common card rows and actions for screen layouts.
 * Ownership: caller owns the parent tree and callback context.
 * Thread/reentrancy: single LVGL thread only.
 * Allocation/lifetime: all returned objects are owned by LVGL.
 * Related: ps_ui_util.h, ps_ui_m3_button, ps_ui_m3_progress.
 */
#include "ui/ps_ui_util.h"

#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_ui_widgets.h"

void ps_ui_pad_media_card(const ps_card_parts *card, int32_t inset) {
    lv_obj_t *card_obj = card ? card->card : NULL;
    ps_ui_pad(card_obj, inset, 0, 0);
}

void ps_ui_card_inset(const ps_card_parts *card, ps_ui_card_insets insets) {
    /* Compact Home panels have less height than the regular card grid. */
    static const struct {
        int32_t pad;
        int32_t row;
        int32_t column;
    } metrics[] = {
        [PS_UI_CARD_COMPACT] = {8, 4, 4}, [PS_UI_CARD_TIGHT] = {4, 0, 0},
        [PS_UI_CARD_TILE] = {4, 4, 0},    [PS_UI_CARD_HOME] = {3, 2, 0},
        [PS_UI_CARD_WIDE] = {16, 4, 0},   [PS_UI_CARD_FLUSH] = {0, 2, 0},
    };
    lv_obj_t *card_obj = card ? card->card : NULL;
    ps_ui_pad(card_obj, ps_ui_m3_scale_px(metrics[insets].pad),
              ps_ui_m3_scale_px(metrics[insets].row), ps_ui_m3_scale_px(metrics[insets].column));
}

lv_obj_t *ps_ui_surface_box(lv_obj_t *parent, int32_t height, ps_ui_m3_role_t bg, bool outline) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, false);
    lv_obj_set_height(box, height);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, 0, 0);
    ps_ui_m3_style_apply_bg(box, bg);
    if (outline)
        ps_ui_m3_style_apply_outline(box, PS_UI_M3_ROLE_OUTLINE_VARIANT);
    ps_ui_m3_style_apply_shape(box, PS_UI_M3_SHAPE_FULL);
    return box;
}

ps_card_parts ps_ui_card_std(lv_obj_t *parent, const char *title, ps_ui_m3_card_variant_t variant) {
    ps_card_parts card = ps_ui_card(parent, title, variant);
    lv_obj_set_width(card.card, LV_PCT(100));
    return card;
}

lv_obj_t *ps_ui_tab_bar(lv_obj_t *parent, const char *const *labels, uint32_t count,
                        uint32_t active, lv_event_cb_t clicked) {
    lv_obj_t *bar = ps_ui_m3_connected_group_create(parent);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *button = ps_ui_m3_connected_group_add(bar, labels[i], i == active, clicked,
                                                        (void *)(uintptr_t)i);
        lv_obj_t *label = lv_obj_get_child(button, 0);
        lv_obj_set_width(button, 0);
        lv_obj_set_flex_grow(button, 1);
        lv_obj_set_width(label, LV_PCT(100));
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    }
    return bar;
}

lv_obj_t *ps_ui_toolbar_row(lv_obj_t *parent) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    return row;
}

lv_obj_t *ps_ui_action_button(lv_obj_t *parent, const char *label,
                              ps_ui_m3_button_variant_t variant, bool disabled,
                              lv_event_cb_t clicked, void *user_data) {
    lv_obj_t *button = ps_ui_m3_button_create(parent, label, variant);
    lv_obj_set_state(button, LV_STATE_DISABLED, disabled);
    if (clicked)
        lv_obj_add_event_cb(button, clicked, LV_EVENT_CLICKED, user_data);
    return button;
}

lv_obj_t *ps_ui_section_header(lv_obj_t *parent, const char *title, const char *action,
                               lv_event_cb_t clicked, void *user_data) {
    lv_obj_t *row = ps_ui_toolbar_row(parent);
    lv_obj_t *heading = ps_ui_label(row, title, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(heading, 1);
    lv_label_set_long_mode(heading, LV_LABEL_LONG_DOT);
    if (action)
        ps_ui_action_button(row, action, PS_UI_M3_BUTTON_OUTLINED, false, clicked, user_data);
    return row;
}

lv_obj_t *ps_ui_kv_row(lv_obj_t *parent, const char *key, const char *value) {
    lv_obj_t *row = ps_ui_toolbar_row(parent);
    ps_ui_caption(row, key, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *text = ps_ui_caption(row, value, PS_UI_M3_ROLE_ON_SURFACE);
    lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(text, 1);
    ps_ui_m3_num(text, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_RIGHT, 0);
    return row;
}

lv_obj_t *ps_ui_stat_bar_row(lv_obj_t *parent, const char *label, const char *value,
                             int32_t percent) {
    lv_obj_t *row = ps_ui_col(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_kv_row(row, label, value);
    lv_obj_t *bar = ps_ui_m3_bar_create(row);
    lv_obj_set_width(bar, LV_PCT(100));
    ps_ui_m3_bar_set_value(bar, percent);
    return row;
}
