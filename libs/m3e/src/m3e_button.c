/*
 * Purpose: creates and styles the Material 3 button family, including
 * hold-to-wobble. Ownership: returned objects belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL owns widgets and their transitions.
 * Related: m3e_tokens, m3e_motion.
 */
#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"
#include "m3e_button_motion.h"

typedef struct {
    m3e_role_t bg;
    m3e_role_t fg;
    bool solid;
    bool outline;
    bool danger;
    bool emphasis;
    int32_t radius;
} variant_style_t;

static variant_style_t variant_style(m3e_button_variant_t variant) {
    variant_style_t st = {M3E_ROLE_PRIMARY, M3E_ROLE_ON_PRIMARY, true, false, false, true, 12};
    switch (variant) {
    case M3E_BUTTON_TONAL:
        st.bg = M3E_ROLE_SECONDARY_CONTAINER;
        st.fg = M3E_ROLE_ON_SECONDARY_CONTAINER;
        st.emphasis = false;
        break;
    case M3E_BUTTON_OUTLINED:
        st.bg = M3E_ROLE_SURFACE;
        st.fg = M3E_ROLE_ON_SURFACE;
        st.solid = false;
        st.outline = true;
        st.emphasis = false;
        break;
    case M3E_BUTTON_TEXT:
        st.bg = M3E_ROLE_SURFACE;
        st.fg = M3E_ROLE_PRIMARY;
        st.solid = false;
        st.emphasis = false;
        break;
    case M3E_BUTTON_STANDARD:
        st.bg = M3E_ROLE_SURFACE_CONTAINER_HIGH;
        st.fg = M3E_ROLE_ON_SURFACE;
        st.outline = true;
        st.emphasis = false;
        break;
    case M3E_BUTTON_DANGER:
    case M3E_BUTTON_ESTOP:
        st.bg = M3E_ROLE_ERROR;
        st.fg = M3E_ROLE_ON_ERROR;
        st.outline = true;
        st.danger = true;
        break;
    case M3E_BUTTON_PILL:
        st.radius = LV_RADIUS_CIRCLE;
        break;
    case M3E_BUTTON_FILLED:
    default:
        break;
    }
    return st;
}

/* Integer RGB scaling so a danger border is a darker red, never a bright ring.
 */
static uint32_t shade_rgb(uint32_t rgb, uint32_t num, uint32_t den) {
    uint32_t r = (((rgb >> 16) & 0xFFu) * num / den) & 0xFFu;
    uint32_t g = (((rgb >> 8) & 0xFFu) * num / den) & 0xFFu;
    uint32_t b = ((rgb & 0xFFu) * num / den) & 0xFFu;
    return (r << 16) | (g << 8) | b;
}

static void apply_morph(lv_obj_t *button) {
    lv_obj_set_style_radius(button, m3e_scale_px(6), LV_STATE_PRESSED);
    lv_obj_set_style_transition(button, m3e__button_radius_transition(true), LV_STATE_PRESSED);
    lv_obj_set_style_transition(button, m3e__button_radius_transition(false), LV_STATE_DEFAULT);
}

static void apply_variant(lv_obj_t *btn, const variant_style_t *st) {
    if (st->solid)
        m3e_style_apply_bg(btn, st->bg);
    lv_obj_set_style_bg_opa(btn, st->solid ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (st->outline) {
        uint32_t border = st->danger ? shade_rgb(m3e_color_hex(M3E_ROLE_ERROR), 3, 4)
                                     : m3e_color_hex(M3E_ROLE_OUTLINE_VARIANT);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_opa(btn, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(border), 0);
    } else {
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_set_style_border_opa(btn, LV_OPA_TRANSP, 0);
    }
    lv_obj_set_style_radius(
        btn, st->radius == LV_RADIUS_CIRCLE ? st->radius : m3e_scale_px(st->radius), 0);
    /* Focus/checked states must never draw a white or primary ring. */
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_opa(btn, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_opa(btn, LV_OPA_TRANSP, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_shadow_width(btn, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_shadow_width(btn, 0, LV_STATE_FOCUS_KEY);
}

static void button_label_state_cb(lv_event_t *e) {
    lv_obj_t *button = lv_event_get_current_target(e);
    lv_obj_t *label = lv_event_get_user_data(e);
    lv_obj_set_state(label, LV_STATE_CHECKED, lv_obj_has_state(button, LV_STATE_CHECKED));
    lv_obj_set_state(label, LV_STATE_DISABLED, lv_obj_has_state(button, LV_STATE_DISABLED));
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *label, m3e_button_variant_t variant) {
    variant_style_t st = variant_style(variant);
    bool compact = m3e_tokens_compact();
    bool estop = variant == M3E_BUTTON_ESTOP;
    int32_t min_h = estop ? (compact ? 44 : 48) : (compact ? 32 : 44);

    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_scrollable(btn, false);
    lv_obj_set_style_min_height(btn, m3e_scale_px(min_h), 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_min_width(btn, m3e_scale_px(compact ? 40 : 64), 0);
    lv_obj_set_style_pad_hor(btn, m3e_scale_px(compact ? 8 : 16), 0);
    lv_obj_set_style_pad_ver(btn, m3e_scale_px(compact ? 4 : 8), 0);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(btn,
                              m3e_scale_px(compact ? 8 : 6)); /* >= 48 px compact touch target */
    apply_variant(btn, &st);
    apply_morph(btn);
    if (st.solid)
        lv_obj_set_style_bg_opa(btn, LV_OPA_80, LV_STATE_PRESSED);
    lv_obj_t *text = m3e_label_create(btn, label, M3E_TEXT_LABEL, st.fg);
    if (compact || st.emphasis)
        lv_obj_set_style_text_font(
            text, m3e_font_resolve(compact ? &lv_font_montserrat_10 : &lv_font_montserrat_16), 0);
    lv_obj_set_style_translate_y(text, m3e_tokens_font_family() == M3E_FONT_MONO ? 0 : 1, 0);
    lv_obj_center(text);
    if (!st.danger) {
        bool tonal = variant == M3E_BUTTON_TONAL;
        lv_obj_set_style_bg_color(btn,
                                  m3e_color(tonal ? M3E_ROLE_PRIMARY : M3E_ROLE_PRIMARY_CONTAINER),
                                  LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_STATE_CHECKED);
        lv_obj_add_style(text,
                         m3e_fg_style(tonal ? M3E_ROLE_ON_PRIMARY : M3E_ROLE_ON_PRIMARY_CONTAINER),
                         LV_STATE_CHECKED);
    }
    lv_obj_set_style_bg_color(btn, m3e_color(M3E_ROLE_ON_SURFACE), LV_STATE_DISABLED);
    lv_obj_set_style_bg_opa(btn, st.solid ? (LV_OPA_COVER * 12 + 50) / 100 : LV_OPA_TRANSP,
                            LV_STATE_DISABLED);
    lv_obj_set_style_border_color(btn, m3e_color(M3E_ROLE_ON_SURFACE), LV_STATE_DISABLED);
    lv_obj_set_style_border_opa(btn, LV_OPA_20, LV_STATE_DISABLED);
    lv_obj_set_style_recolor_opa(btn, LV_OPA_TRANSP, LV_STATE_DISABLED);
    lv_obj_add_style(text, m3e_fg_style(M3E_ROLE_ON_SURFACE), LV_STATE_DISABLED);
    lv_obj_set_style_text_opa(text, LV_OPA_70, LV_STATE_DISABLED);
    lv_obj_add_event_cb(btn, button_label_state_cb, LV_EVENT_STATE_CHANGED, text);
    return btn;
}

lv_obj_t *m3e_button_create(lv_obj_t *parent, const char *label, m3e_button_variant_t variant) {
    return make_button(parent, label, variant);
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
    lv_obj_set_state(button, LV_STATE_CHECKED, checked);
    if (text)
        lv_obj_set_state(text, LV_STATE_CHECKED, checked);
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
