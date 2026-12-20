/*
 * Purpose: creates and updates the adaptive rail/bottom navigation widget.
 * Ownership: state and buttons belong to the nav object's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: state freed on LV_EVENT_DELETE; item labels are borrowed.
 * Related: m3e_tokens.
 */
#include "m3e/m3e_nav.h"

#include "m3e/m3e_icon.h"
#include "m3e/m3e_tokens.h"

typedef struct {
    m3e_nav_item_t items[M3E_NAV_MAX_ITEMS];
    lv_obj_t *buttons[M3E_NAV_MAX_ITEMS];
    size_t count;
    int32_t selected;
    m3e_nav_layout_t layout;
    bool adaptive;
    bool icon_only;
    bool compact;
    bool labels_visible;
    m3e_role_t fg_override[M3E_NAV_MAX_ITEMS];
    m3e_role_t fg_applied[M3E_NAV_MAX_ITEMS];
} nav_state_t;

static m3e_role_t item_fg_role(const nav_state_t *st, size_t index, bool selected) {
    if (index < M3E_NAV_MAX_ITEMS && st->fg_override[index] < M3E_ROLE_COUNT)
        return st->fg_override[index];
    return selected ? M3E_ROLE_ON_PRIMARY_CONTAINER : M3E_ROLE_ON_SURFACE_VARIANT;
}

static void apply_item_fg(nav_state_t *st, size_t index, lv_obj_t *btn, bool selected) {
    m3e_role_t role = item_fg_role(st, index, selected);
    m3e_role_t old = st->fg_applied[index];
    if (role == old)
        return;
    for (uint32_t c = 0; c < lv_obj_get_child_count(btn); c++) {
        lv_obj_t *child = lv_obj_get_child(btn, (int32_t)c);
        if (!child)
            continue;
        lv_obj_remove_style(child, m3e_fg_style(old), 0);
        lv_obj_add_style(child, m3e_fg_style(role), 0);
    }
    st->fg_applied[index] = role;
}

static void apply_item_fonts(nav_state_t *st, size_t index, lv_obj_t *btn) {
    lv_obj_t *sym = lv_obj_get_child(btn, 0);
    lv_obj_t *txt = lv_obj_get_child(btn, 1);
    bool labels = !st->icon_only && (!st->compact || st->labels_visible);
    if (sym && lv_obj_check_type(sym, &lv_label_class))
        lv_obj_set_style_text_font(sym, m3e_font_resolve(&lv_font_montserrat_20), 0);
    if (txt) {
        lv_obj_set_hidden(txt, !labels);
        lv_obj_set_style_text_font(
            txt, m3e_font_resolve(st->compact ? &lv_font_montserrat_10 : &lv_font_montserrat_12),
            0);
        lv_obj_set_style_text_align(txt, LV_TEXT_ALIGN_CENTER, 0);
    }
    apply_item_fg(st, index, btn, (int32_t)index == st->selected);
}

static void style_item(nav_state_t *st, size_t i, bool selected) {
    lv_obj_t *btn = st->buttons[i];
    if (!btn)
        return;
    lv_obj_remove_style(btn, m3e_bg_style(M3E_ROLE_PRIMARY_CONTAINER), 0);
    lv_obj_remove_style(btn, m3e_bg_style(M3E_ROLE_SURFACE_CONTAINER), 0);
    /* Unselected items are pure rail: no fill and no outline box at all.
     * Selected items are the only filled pill in the rail. */
    if (selected)
        lv_obj_add_style(btn, m3e_bg_style(M3E_ROLE_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(btn, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btn, selected ? 1 : 0, 0);
    lv_obj_set_style_border_opa(btn, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(btn, m3e_color(M3E_ROLE_PRIMARY), 0);
    lv_obj_set_style_outline_width(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, m3e_scale_px(12), 0);
    apply_item_fg(st, i, btn, selected);
}

static void apply_layout(lv_obj_t *nav) {
    nav_state_t *st = lv_obj_get_user_data(nav);
    if (!st)
        return;
    bool rail = st->layout == M3E_NAV_RAIL;
    lv_obj_set_flex_flow(nav, rail ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(nav, rail ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_SPACE_EVENLY,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(nav, st->compact ? m3e_scale_px(2) : m3e_space(1), 0);
    lv_obj_set_style_pad_gap(nav, st->compact ? 0 : m3e_space(1), 0);
    int32_t item_h =
        st->icon_only ? m3e_scale_px(44) : (st->compact ? m3e_scale_px(40) : m3e_scale_px(56));
    if (rail) {
        int32_t available = lv_obj_get_height(nav) - m3e_scale_px(8);
        while (item_h > m3e_scale_px(36) && item_h * (int32_t)st->count > available)
            item_h -= m3e_scale_px(4);
    }
    for (size_t i = 0; i < st->count; i++) {
        lv_obj_t *btn = st->buttons[i];
        if (!btn)
            continue;
        lv_obj_set_height(btn, item_h);
        lv_obj_set_width(btn, rail ? LV_PCT(100) : LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(btn, rail ? 0 : 1);
        lv_obj_set_style_pad_ver(btn, st->compact ? m3e_scale_px(2) : m3e_space(1), 0);
        lv_obj_set_style_pad_hor(btn, st->compact ? 0 : m3e_space(1), 0);
        lv_obj_set_style_pad_row(btn, 0, 0);
        apply_item_fonts(st, i, btn);
    }
}

static void select_event(lv_event_t *e) {
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *nav = lv_obj_get_parent(btn);
    nav_state_t *st = lv_obj_get_user_data(nav);
    if (!st)
        return;
    for (size_t i = 0; i < st->count; i++) {
        if (st->buttons[i] != btn)
            continue;
        m3e_nav_set_selected(nav, (int32_t)i);
        break;
    }
}

static void size_event(lv_event_t *e) {
    lv_obj_t *nav = lv_event_get_current_target(e);
    nav_state_t *st = lv_obj_get_user_data(nav);
    if (!st || !st->adaptive)
        return;
    int32_t w = lv_obj_get_width(nav);
    int32_t h = lv_obj_get_height(nav);
    if (w <= 0 || h <= 0)
        return;
    /* Rails suit tall layouts, while wide panels use a bottom navigation bar. */
    m3e_nav_layout_t want = h > w ? M3E_NAV_RAIL : M3E_NAV_BAR;
    if (want != st->layout) {
        st->layout = want;
        apply_layout(nav);
    }
}

static void delete_event(lv_event_t *e) {
    nav_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

lv_obj_t *m3e_nav_create(lv_obj_t *parent, const m3e_nav_item_t *items, size_t count) {
    if (!items)
        count = 0;
    lv_obj_t *nav = lv_obj_create(parent);
    lv_obj_set_scrollable(nav, false);
    nav_state_t *st = lv_malloc(sizeof(*st));
    if (!st) {
        lv_obj_delete(nav);
        return NULL;
    }
    lv_memset(st, 0, sizeof(*st));
    for (size_t i = 0; i < M3E_NAV_MAX_ITEMS; i++)
        st->fg_override[i] = M3E_ROLE_COUNT;
    st->count = count > M3E_NAV_MAX_ITEMS ? M3E_NAV_MAX_ITEMS : count;
    st->selected = 0;
    st->layout = M3E_NAV_BAR;
    st->adaptive = true;
    for (size_t i = 0; i < st->count; i++)
        st->items[i] = items[i];
    lv_obj_set_user_data(nav, st);
    lv_obj_add_event_cb(nav, delete_event, LV_EVENT_DELETE, st);
    lv_obj_add_event_cb(nav, size_event, LV_EVENT_SIZE_CHANGED, NULL);
    lv_obj_set_style_bg_opa(nav, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(nav, 0, 0);
    lv_obj_set_style_pad_all(nav, m3e_space(1), 0);
    lv_obj_set_style_pad_gap(nav, m3e_space(1), 0);
    for (size_t i = 0; i < st->count; i++) {
        lv_obj_t *btn = lv_button_create(nav);
        lv_obj_set_scrollable(btn, false);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_all(btn, m3e_space(1), 0);
        lv_obj_set_style_pad_row(btn, 0, 0);
        lv_obj_set_style_radius(btn, m3e_scale_px(12), 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_set_style_outline_width(btn, 0, 0);
        lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUSED);
        lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUS_KEY);
        lv_obj_set_style_outline_opa(btn, LV_OPA_TRANSP, LV_STATE_FOCUSED);
        lv_obj_set_ext_click_area(btn, m3e_scale_px(8));
        if (st->items[i].icon != M3E_ICON_NONE)
            m3e_icon_create(btn, st->items[i].icon, m3e_scale_px(20), M3E_ROLE_ON_SURFACE_VARIANT);
        else
            m3e_label_create(btn, st->items[i].symbol ? st->items[i].symbol : "", M3E_TEXT_LABEL,
                             M3E_ROLE_ON_SURFACE_VARIANT);
        m3e_label_create(btn, st->items[i].label ? st->items[i].label : "", M3E_TEXT_LABEL,
                         M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_add_event_cb(btn, select_event, LV_EVENT_CLICKED, NULL);
        st->buttons[i] = btn;
        st->fg_applied[i] = M3E_ROLE_ON_SURFACE_VARIANT;
    }
    m3e_nav_set_selected(nav, 0);
    apply_layout(nav);
    return nav;
}

void m3e_nav_set_layout(lv_obj_t *nav, m3e_nav_layout_t layout) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st)
        return;
    st->adaptive = false;
    st->layout = layout;
    apply_layout(nav);
}

m3e_nav_layout_t m3e_nav_layout(const lv_obj_t *nav) {
    nav_state_t *st = nav ? lv_obj_get_user_data((lv_obj_t *)nav) : NULL;
    return st ? st->layout : M3E_NAV_BAR;
}

void m3e_nav_set_adaptive(lv_obj_t *nav, bool adaptive) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (st)
        st->adaptive = adaptive;
}

void m3e_nav_set_selected(lv_obj_t *nav, int32_t index) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st || index < 0 || (size_t)index >= st->count)
        return;
    st->selected = index;
    for (size_t i = 0; i < st->count; i++)
        style_item(st, i, (int32_t)i == index);
    lv_obj_send_event(nav, LV_EVENT_VALUE_CHANGED, NULL);
}

int32_t m3e_nav_selected(const lv_obj_t *nav) {
    nav_state_t *st = nav ? lv_obj_get_user_data((lv_obj_t *)nav) : NULL;
    return st ? st->selected : -1;
}

void m3e_nav_refresh(lv_obj_t *nav) {
    apply_layout(nav);
}

void m3e_nav_set_icon_only(lv_obj_t *nav, bool icon_only) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st)
        return;
    st->icon_only = icon_only;
    for (size_t i = 0; i < st->count; i++) {
        lv_obj_t *btn = st->buttons[i];
        if (!btn)
            continue;
        apply_item_fonts(st, i, btn);
        lv_obj_set_height(btn, icon_only ? m3e_scale_px(44)
                                         : (st->compact ? m3e_scale_px(40) : m3e_scale_px(56)));
    }
}

void m3e_nav_set_compact(lv_obj_t *nav, bool labels_visible) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st)
        return;
    st->compact = true;
    st->labels_visible = labels_visible;
    apply_layout(nav);
    for (size_t i = 0; i < st->count; i++)
        style_item(st, i, (int32_t)i == st->selected);
}

void m3e_nav_set_change_cb(lv_obj_t *nav, lv_event_cb_t cb) {
    if (nav && cb)
        lv_obj_add_event_cb(nav, cb, LV_EVENT_VALUE_CHANGED, NULL);
}

void m3e_nav_set_item_fg_role(lv_obj_t *nav, size_t index, m3e_role_t role) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st || index >= st->count || index >= M3E_NAV_MAX_ITEMS)
        return;
    st->fg_override[index] = role < M3E_ROLE_COUNT ? role : M3E_ROLE_COUNT;
    style_item(st, index, (int32_t)index == st->selected);
}
