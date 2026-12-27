/*
 * Purpose: common card rows and actions for screen layouts.
 * Ownership: caller owns the parent tree and callback context.
 * Thread/reentrancy: single LVGL thread only.
 * Allocation/lifetime: all returned objects are owned by LVGL.
 * Related: ps_ui_util.h, ps_ui_m3_button, ps_ui_m3_progress.
 */
#include "ui/ps_ui_util.h"

#include "m3_tpl_divider.h"
#include "m3_tpl_list_item.h"
#include "m3_tpl_surface.h"
#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_ui_widgets.h"

static void tpl_divider_free(lv_event_t *event) {
    m3_tpl_divider_state_t *state = lv_event_get_user_data(event);
    if (!state)
        return;
    m3_tpl_divider_destroy(state);
    lv_free(state);
}

static void tpl_surface_free(lv_event_t *event) {
    m3_tpl_surface_state_t *state = lv_event_get_user_data(event);
    if (!state)
        return;
    m3_tpl_surface_destroy(state);
    lv_free(state);
}

static m3_surface_tone_t role_surface_tone(ps_ui_m3_role_t bg, bool *exact) {
    *exact = true;
    switch (bg) {
    case PS_UI_M3_ROLE_SURFACE:
        return M3_SURFACE_BASE;
    case PS_UI_M3_ROLE_SURFACE_LOW:
        return M3_SURFACE_CONTAINER_LOW;
    case PS_UI_M3_ROLE_SURFACE_CONTAINER:
        return M3_SURFACE_CONTAINER;
    case PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH:
        return M3_SURFACE_CONTAINER_HIGH;
    default:
        *exact = false;
        return M3_SURFACE_CONTAINER;
    }
}

lv_obj_t *ps_ui_m3_divider(lv_obj_t *parent, bool vertical, float inset_dp) {
    const m3_context_t *ctx = ps_ui_m3_context();
    if (!parent || !ctx)
        return NULL;
    m3_tpl_divider_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    const m3_tpl_divider_cfg_t cfg = {.vertical = vertical, .inset_dp = inset_dp};
    lv_obj_t *root = m3_tpl_divider_create(parent, ctx, state, &cfg);
    if (!root || !lv_obj_add_event_cb(root, tpl_divider_free, LV_EVENT_DELETE, state)) {
        m3_tpl_divider_destroy(state);
        lv_free(state);
        return NULL;
    }
    return root;
}

lv_obj_t *ps_ui_m3_surface(lv_obj_t *parent, ps_ui_m3_role_t bg, int32_t radius_dp,
                           int32_t padding_dp, bool outlined) {
    const m3_context_t *ctx = ps_ui_m3_context();
    if (!parent || !ctx)
        return NULL;
    m3_tpl_surface_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    bool exact_tone = true;
    const m3_tpl_surface_cfg_t cfg = {
        .tone = role_surface_tone(bg, &exact_tone),
        .elevation = 0,
        .radius_dp = radius_dp,
        .padding_dp = padding_dp,
        .outlined = outlined,
    };
    lv_obj_t *root = m3_tpl_surface_create(parent, ctx, state, &cfg);
    if (!root || !lv_obj_add_event_cb(root, tpl_surface_free, LV_EVENT_DELETE, state)) {
        m3_tpl_surface_destroy(state);
        lv_free(state);
        return NULL;
    }
    if (!exact_tone)
        ps_ui_m3_style_apply_bg(root, bg);
    return root;
}

static void kv_item_layout(m3_tpl_list_item_state_t *state) {
    if (!state || !state->root || !state->row)
        return;
    lv_obj_set_overflow_visible(state->root, false);
    lv_obj_set_height(state->root, LV_SIZE_CONTENT);
    ps_ui_m3_num(state->root, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    if (state->face)
        ps_ui_m3_num(state->face, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(state->row, LV_STYLE_MIN_HEIGHT, 0, 0);
    ps_ui_m3_num(state->row, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(state->row, LV_STYLE_PAD_RIGHT, 0, 0);
    ps_ui_m3_num(state->row, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(state->row, LV_STYLE_PAD_BOTTOM, 0, 0);
    ps_ui_m3_num(state->row, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    lv_obj_set_flex_align(state->row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    if (state->text_column) {
        lv_obj_set_width(state->text_column, LV_SIZE_CONTENT);
        ps_ui_m3_num(state->text_column, LV_STYLE_MAX_WIDTH, LV_PCT(48), 0);
        ps_ui_m3_num(state->text_column, LV_STYLE_PAD_ROW, 0, 0);
    }
    if (state->headline) {
        lv_obj_set_width(state->headline, LV_SIZE_CONTENT);
        ps_ui_m3_num(state->headline, LV_STYLE_MAX_WIDTH, LV_PCT(100), 0);
        ps_ui_text_font(state->headline, ps_ui_m3_font_base(12));
        ps_ui_m3_role(state->headline, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE_VARIANT, 0);
        lv_label_set_long_mode(state->headline, LV_LABEL_LONG_DOT);
    }
    if (state->trailing.box) {
        lv_obj_set_width(state->trailing.box, 0);
        lv_obj_set_flex_grow(state->trailing.box, 1);
        lv_obj_set_height(state->trailing.box, LV_SIZE_CONTENT);
    }
    if (state->trailing.label) {
        ps_ui_text_font(state->trailing.label, ps_ui_m3_font_base(12));
        ps_ui_m3_role(state->trailing.label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE, 0);
        ps_ui_m3_num(state->trailing.label, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(state->trailing.label, LV_LABEL_LONG_DOT);
    }
}

static void kv_item_event(lv_event_t *event) {
    m3_tpl_list_item_state_t *state = lv_event_get_user_data(event);
    lv_event_code_t code = lv_event_get_code(event);
    if (!state)
        return;
    if (code == LV_EVENT_DELETE) {
        m3_tpl_list_item_destroy(state);
        lv_free(state);
    } else if (code == LV_EVENT_SIZE_CHANGED) {
        kv_item_layout(state);
    }
}

lv_obj_t *ps_ui_m3_kv_item(lv_obj_t *parent, const char *key, const char *value) {
    const m3_context_t *ctx = ps_ui_m3_context();
    if (!parent || !ctx)
        return NULL;
    m3_tpl_list_item_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    const m3_tpl_list_item_cfg_t cfg = {
        .lines = M3_LIST_ITEM_ONE_LINE,
        .headline = key ? key : "",
        .trailing = {.kind = M3_LIST_ITEM_SLOT_TEXT, .text = value ? value : ""},
        .interactive = false,
    };
    lv_obj_t *root = m3_tpl_list_item_create(parent, ctx, state, &cfg);
    if (!root || !lv_obj_add_event_cb(root, kv_item_event, LV_EVENT_DELETE, state) ||
        !lv_obj_add_event_cb(root, kv_item_event, LV_EVENT_SIZE_CHANGED, state)) {
        m3_tpl_list_item_destroy(state);
        lv_free(state);
        return NULL;
    }
    kv_item_layout(state);
    return root;
}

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
    lv_obj_t *box = ps_ui_m3_surface(parent, bg, 0, 0, outline);
    if (!box)
        return NULL;
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, false);
    lv_obj_set_height(box, height);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, 0, 0);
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
    lv_obj_t *bar = ps_ui_segment(parent, labels, count, active, clicked);
    ps_ui_segment_fill(bar);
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
    return ps_ui_m3_kv_item(parent, key, value);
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
