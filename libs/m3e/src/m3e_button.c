/*
 * Purpose: creates and styles the Material 3 button family, including hold-to-wobble.
 * Ownership: returned objects belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: hold state allocated at create and freed on delete.
 * Related: m3e_tokens, m3e_motion.
 */
#include "m3e/m3e_button.h"

#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"

#define M3E_HOLD_MS 550U

typedef struct {
    lv_event_cb_t cb;
    uint32_t pressed_at;
} hold_state_t;

static void apply_variant(lv_obj_t *btn, m3e_button_variant_t variant) {
    m3e_role_t bg = M3E_ROLE_PRIMARY, fg = M3E_ROLE_ON_PRIMARY;
    switch (variant) {
    case M3E_BUTTON_TONAL:
        bg = M3E_ROLE_SECONDARY_CONTAINER;
        fg = M3E_ROLE_ON_SECONDARY_CONTAINER;
        break;
    case M3E_BUTTON_OUTLINED:
        bg = M3E_ROLE_SURFACE;
        fg = M3E_ROLE_PRIMARY;
        break;
    case M3E_BUTTON_TEXT:
        bg = M3E_ROLE_SURFACE;
        fg = M3E_ROLE_PRIMARY;
        lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
        break;
    case M3E_BUTTON_DANGER:
        bg = M3E_ROLE_ERROR;
        fg = M3E_ROLE_ON_ERROR;
        break;
    case M3E_BUTTON_FILLED:
    default:
        break;
    }
    if (variant == M3E_BUTTON_ESTOP) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(0xDC2626), 0);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
        lv_obj_t *label = lv_obj_get_child(btn, 0);
        if (label)
            lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
    } else if (variant != M3E_BUTTON_TEXT) {
        m3e_style_apply_bg(btn, bg);
    }
    if (variant == M3E_BUTTON_OUTLINED) {
        m3e_style_apply_outline(btn, M3E_ROLE_PRIMARY);
    }
    m3e_style_apply_shape(btn, M3E_SHAPE_FULL);
    lv_obj_set_style_text_color(btn, m3e_color(fg), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_80, LV_STATE_PRESSED);
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *label, m3e_button_variant_t variant,
                             m3e_role_t label_role) {
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_scrollable(btn, false);
    lv_obj_set_style_min_height(btn, 48, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_min_width(btn, 64, 0);
    lv_obj_set_style_pad_hor(btn, 16, 0);
    lv_obj_set_style_pad_ver(btn, 10, 0);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    apply_variant(btn, variant);
    lv_obj_t *text = m3e_label_create(btn, label, M3E_TEXT_BODY, label_role);
    lv_obj_center(text);
    lv_obj_add_style(text, m3e_fg_style(M3E_ROLE_ON_PRIMARY_CONTAINER), LV_STATE_CHECKED);
    return btn;
}

lv_obj_t *m3e_button_create(lv_obj_t *parent, const char *label, m3e_button_variant_t variant) {
    m3e_role_t fg = M3E_ROLE_ON_PRIMARY;
    switch (variant) {
    case M3E_BUTTON_TONAL:
        fg = M3E_ROLE_ON_SECONDARY_CONTAINER;
        break;
    case M3E_BUTTON_OUTLINED:
    case M3E_BUTTON_TEXT:
        fg = M3E_ROLE_PRIMARY;
        break;
    case M3E_BUTTON_DANGER:
        fg = M3E_ROLE_ON_ERROR;
        break;
    case M3E_BUTTON_ESTOP:
        fg = M3E_ROLE_ON_ERROR;
        break;
    case M3E_BUTTON_FILLED:
    default:
        break;
    }
    return make_button(parent, label, variant, fg);
}

void m3e_button_set_label(lv_obj_t *button, const char *label) {
    if (!button)
        return;
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text)
        lv_label_set_text(text, label ? label : "");
}

void m3e_button_set_checked(lv_obj_t *button, bool checked) {
    if (!button)
        return;
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (checked) {
        lv_obj_add_state(button, LV_STATE_CHECKED);
        if (text)
            lv_obj_add_state(text, LV_STATE_CHECKED);
    } else {
        lv_obj_remove_state(button, LV_STATE_CHECKED);
        if (text)
            lv_obj_remove_state(text, LV_STATE_CHECKED);
    }
}

bool m3e_button_get_checked(const lv_obj_t *button) {
    return button && lv_obj_has_state((lv_obj_t *)button, LV_STATE_CHECKED);
}

lv_obj_t *m3e_button_group_create(lv_obj_t *parent) {
    lv_obj_t *group = lv_obj_create(parent);
    lv_obj_set_scrollable(group, false);
    lv_obj_set_size(group, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(group, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(group, 0, 0);
    lv_obj_set_style_pad_all(group, 0, 0);
    lv_obj_set_style_pad_column(group, m3e_space(2), 0);
    lv_obj_set_style_pad_row(group, m3e_space(2), 0);
    lv_obj_set_flex_flow(group, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(group, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return group;
}

void m3e_button_group_add(lv_obj_t *group, lv_obj_t *button) {
    if (!group || !button)
        return;
    if (lv_obj_get_parent(button) != group)
        lv_obj_set_parent(button, group);
}

lv_obj_t *m3e_split_button_create(lv_obj_t *parent, const char *label, const char *menu_label) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, 2, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    m3e_button_create(row, label, M3E_BUTTON_FILLED);
    lv_obj_t *menu_btn = m3e_button_create(row, menu_label ? menu_label : "v", M3E_BUTTON_TONAL);
    lv_obj_set_style_min_width(menu_btn, 48, 0);
    lv_obj_set_style_pad_hor(menu_btn, 8, 0);
    return row;
}

static void hold_apply_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    /* Stop the wobble before invoking caller code: the callback may delete the button. */
    lv_event_cb_t cb = st && st->cb && lv_tick_elaps(st->pressed_at) >= M3E_HOLD_MS ? st->cb : NULL;
    m3e_motion_wobble_stop(btn);
    if (cb)
        cb(e);
}

static void hold_lost_cb(lv_event_t *e) {
    m3e_motion_wobble_stop(lv_event_get_target(e));
}

static void hold_press_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    if (st)
        st->pressed_at = lv_tick_get();
    m3e_motion_wobble_start(lv_event_get_target(e));
}

static void hold_delete_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

static hold_state_t *hold_state(lv_obj_t *btn) {
    hold_state_t *st = lv_obj_get_user_data(btn);
    if (!st) {
        st = lv_malloc(sizeof(*st));
        if (!st)
            return NULL;
        st->cb = NULL;
        st->pressed_at = 0;
        lv_obj_set_user_data(btn, st);
        lv_obj_add_event_cb(btn, hold_delete_cb, LV_EVENT_DELETE, st);
        lv_obj_add_event_cb(btn, hold_press_cb, LV_EVENT_PRESSED, st);
        lv_obj_add_event_cb(btn, hold_apply_cb, LV_EVENT_RELEASED, st);
        lv_obj_add_event_cb(btn, hold_lost_cb, LV_EVENT_PRESS_LOST, st);
    }
    return st;
}

lv_obj_t *m3e_hold_button_create(lv_obj_t *parent, const char *label, lv_event_cb_t on_complete) {
    lv_obj_t *btn = m3e_button_create(parent, label, M3E_BUTTON_FILLED);
    hold_state_t *st = hold_state(btn);
    if (st)
        st->cb = on_complete;
    return btn;
}

void m3e_hold_button_set_cb(lv_obj_t *button, lv_event_cb_t on_complete) {
    if (!button)
        return;
    hold_state_t *st = hold_state(button);
    if (st)
        st->cb = on_complete;
}
