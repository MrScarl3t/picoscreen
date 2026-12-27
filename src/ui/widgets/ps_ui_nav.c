/*
 * Purpose: creates and updates the adaptive rail/bottom navigation widget.
 * Ownership: state and buttons belong to the nav object's LVGL tree.
 * Thread/reentrancy: single UI thread only; callbacks are not reentrant.
 * Allocation/lifetime: state freed on LV_EVENT_DELETE; item labels are borrowed.
 * Related: ui/widgets/ps_ui_nav.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_ui_nav.h"

#include "ui/ps_ui_m3.h"

typedef struct {
    ps_ui_m3_nav_item_t items[PS_UI_M3_NAV_MAX_ITEMS];
    lv_obj_t *buttons[PS_UI_M3_NAV_MAX_ITEMS];
    size_t count;
    int32_t selected;
    ps_ui_m3_nav_layout_t layout;
    bool adaptive;
    bool icon_only;
    bool compact;
    bool labels_visible;
    ps_ui_m3_role_t fg_override[PS_UI_M3_NAV_MAX_ITEMS];
    ps_ui_m3_role_t fg_applied[PS_UI_M3_NAV_MAX_ITEMS];
} nav_state_t;

static void ps_nav_pad_all(lv_obj_t *obj, int32_t px) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, px, 0);
}

static void ps_nav_pad_hor(lv_obj_t *obj, int32_t px) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, px, 0);
}

static void ps_nav_pad_ver(lv_obj_t *obj, int32_t px) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, px, 0);
}

static ps_ui_m3_role_t ps_nav_item_fg_role(const nav_state_t *st, size_t index, bool selected) {
    if (index < PS_UI_M3_NAV_MAX_ITEMS && st->fg_override[index] < PS_UI_M3_ROLE_COUNT)
        return st->fg_override[index];
    return selected ? PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER : PS_UI_M3_ROLE_ON_SURFACE_VARIANT;
}

static void ps_nav_apply_item_fg(nav_state_t *st, size_t index, lv_obj_t *btn, bool selected) {
    ps_ui_m3_role_t role = ps_nav_item_fg_role(st, index, selected);
    ps_ui_m3_role_t old = st->fg_applied[index];
    if (role == old)
        return;
    lv_obj_t *pill = lv_obj_get_child(btn, 0);
    lv_obj_t *icon = pill ? lv_obj_get_child(pill, 0) : NULL;
    if (!icon)
        return;
    lv_obj_remove_style(icon, ps_ui_m3_fg_style(old), 0);
    lv_obj_add_style(icon, ps_ui_m3_fg_style(role), 0);
    st->fg_applied[index] = role;
}

static void ps_nav_apply_item_fonts(nav_state_t *st, size_t index, lv_obj_t *btn) {
    lv_obj_t *pill = lv_obj_get_child(btn, 0);
    lv_obj_t *sym = pill ? lv_obj_get_child(pill, 0) : NULL;
    lv_obj_t *txt = lv_obj_get_child(btn, 1);
    bool labels = !st->icon_only && st->labels_visible;
    if (pill)
        lv_obj_set_size(pill, ps_ui_m3_scale_px(st->compact ? 38 : 52),
                        ps_ui_m3_scale_px(labels ? 26 : 30));
    if (sym && lv_obj_check_type(sym, &lv_label_class)) {
        const lv_font_t *font = ps_ui_m3_font_resolve(ps_ui_m3_font_base(20));
        if (font)
            ps_ui_m3_ptr(sym, LV_STYLE_TEXT_FONT, font, 0);
    }
    if (txt) {
        lv_obj_set_hidden(txt, !labels);
        const lv_font_t *font =
            ps_ui_m3_font_resolve(st->compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(12));
        if (font)
            ps_ui_m3_ptr(txt, LV_STYLE_TEXT_FONT, font, 0);
        ps_ui_m3_num(txt, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    }
    ps_nav_apply_item_fg(st, index, btn, (int32_t)index == st->selected);
}

static void ps_nav_style_item(nav_state_t *st, size_t i, bool selected) {
    lv_obj_t *btn = st->buttons[i];
    if (!btn)
        return;
    lv_obj_t *pill = lv_obj_get_child(btn, 0);
    if (pill)
        ps_ui_m3_num(pill, LV_STYLE_BG_OPA, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    ps_nav_apply_item_fg(st, i, btn, selected);
}

static void ps_nav_apply_layout(lv_obj_t *nav) {
    nav_state_t *st = lv_obj_get_user_data(nav);
    if (!st)
        return;
    bool rail = st->layout == PS_UI_M3_NAV_RAIL;
    lv_obj_set_flex_flow(nav, rail ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(nav, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_nav_pad_all(nav, st->compact ? ps_ui_m3_scale_px(2) : ps_ui_m3_space(1));
    int32_t gap = st->compact ? 0 : ps_ui_m3_space(1);
    ps_ui_m3_num(nav, LV_STYLE_PAD_ROW, gap, 0);
    ps_ui_m3_num(nav, LV_STYLE_PAD_COLUMN, gap, 0);
    int32_t item_h = st->icon_only ? ps_ui_m3_scale_px(44)
                                   : (st->compact ? ps_ui_m3_scale_px(40) : ps_ui_m3_scale_px(56));
    for (size_t i = 0; i < st->count; i++) {
        lv_obj_t *btn = st->buttons[i];
        if (!btn)
            continue;
        lv_obj_set_height(btn, item_h);
        lv_obj_set_width(btn, rail ? LV_PCT(100) : LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(btn, 1);
        ps_nav_pad_ver(btn, st->compact ? ps_ui_m3_scale_px(2) : ps_ui_m3_space(1));
        if (rail)
            ps_ui_m3_num(btn, LV_STYLE_PAD_TOP, 0, 0);
        ps_nav_pad_hor(btn, st->compact ? 0 : ps_ui_m3_space(1));
        ps_ui_m3_num(btn, LV_STYLE_PAD_ROW, 0, 0);
        ps_nav_apply_item_fonts(st, i, btn);
    }
}

static void ps_nav_select_event(lv_event_t *e) {
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *nav = lv_obj_get_parent(btn);
    nav_state_t *st = lv_obj_get_user_data(nav);
    if (!st)
        return;
    for (size_t i = 0; i < st->count; i++) {
        if (st->buttons[i] != btn)
            continue;
        ps_ui_m3_nav_set_selected(nav, (int32_t)i);
        break;
    }
}

static void ps_nav_size_event(lv_event_t *e) {
    lv_obj_t *nav = lv_event_get_current_target(e);
    nav_state_t *st = lv_obj_get_user_data(nav);
    if (!st || !st->adaptive)
        return;
    int32_t w = lv_obj_get_width(nav);
    int32_t h = lv_obj_get_height(nav);
    if (w <= 0 || h <= 0)
        return;
    /* Rails suit tall layouts, while wide panels use a bottom navigation bar. */
    ps_ui_m3_nav_layout_t want = h > w ? PS_UI_M3_NAV_RAIL : PS_UI_M3_NAV_BAR;
    if (want != st->layout) {
        st->layout = want;
        ps_nav_apply_layout(nav);
    }
}

static void ps_nav_delete_event(lv_event_t *e) {
    nav_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

static bool ps_nav_build_item(lv_obj_t *nav, nav_state_t *st, size_t i) {
    lv_obj_t *btn = lv_button_create(nav);
    if (!btn)
        return false;
    lv_obj_set_scrollable(btn, false);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_nav_pad_all(btn, ps_ui_m3_space(1));
    ps_ui_m3_num(btn, LV_STYLE_PAD_ROW, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(btn, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    lv_obj_set_ext_click_area(btn, ps_ui_m3_scale_px(8));
    lv_obj_t *pill = lv_obj_create(btn);
    if (!pill)
        return false;
    lv_obj_set_scrollable(pill, false);
    lv_obj_set_clickable(pill, false);
    ps_nav_pad_all(pill, 0);
    ps_ui_m3_num(pill, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_apply_bg(pill, PS_UI_M3_ROLE_PRIMARY_CONTAINER);
    ps_ui_m3_apply_shape(pill, PS_UI_M3_SHAPE_FULL);
    lv_obj_t *icon =
        st->items[i].icon != PS_UI_M3_ICON_NONE
            ? ps_ui_m3_icon_create(pill, st->items[i].icon, ps_ui_m3_scale_px(20),
                                   PS_UI_M3_ROLE_ON_SURFACE_VARIANT)
            : ps_ui_m3_label_create(pill, st->items[i].symbol ? st->items[i].symbol : "",
                                    PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    if (!icon)
        return false;
    lv_obj_center(icon);
    lv_obj_t *label = ps_ui_m3_label_create(btn, st->items[i].label ? st->items[i].label : "",
                                            PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    if (!label)
        return false;
    if (!lv_obj_add_event_cb(btn, ps_nav_select_event, LV_EVENT_CLICKED, NULL))
        return false;
    st->buttons[i] = btn;
    st->fg_applied[i] = PS_UI_M3_ROLE_ON_SURFACE_VARIANT;
    return true;
}

lv_obj_t *ps_ui_m3_nav_create(lv_obj_t *parent, const ps_ui_m3_nav_item_t *items, size_t count) {
    if (!parent)
        return NULL;
    if (!items)
        count = 0;
    lv_obj_t *nav = lv_obj_create(parent);
    if (!nav)
        return NULL;
    lv_obj_set_scrollable(nav, false);
    nav_state_t *st = lv_malloc_zeroed(sizeof(*st));
    if (!st) {
        lv_obj_delete(nav);
        return NULL;
    }
    for (size_t i = 0; i < PS_UI_M3_NAV_MAX_ITEMS; i++)
        st->fg_override[i] = PS_UI_M3_ROLE_COUNT;
    st->count = count > PS_UI_M3_NAV_MAX_ITEMS ? PS_UI_M3_NAV_MAX_ITEMS : count;
    st->selected = 0;
    st->layout = PS_UI_M3_NAV_BAR;
    st->adaptive = true;
    st->compact = false;
    st->labels_visible = true;
    for (size_t i = 0; i < st->count; i++)
        st->items[i] = items[i];
    lv_obj_set_user_data(nav, st);
    if (!lv_obj_add_event_cb(nav, ps_nav_delete_event, LV_EVENT_DELETE, st)) {
        lv_obj_set_user_data(nav, NULL);
        lv_free(st);
        lv_obj_delete(nav);
        return NULL;
    }
    if (!lv_obj_add_event_cb(nav, ps_nav_size_event, LV_EVENT_SIZE_CHANGED, NULL)) {
        lv_obj_delete(nav);
        return NULL;
    }
    ps_ui_m3_num(nav, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(nav, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_nav_pad_all(nav, ps_ui_m3_space(1));
    ps_ui_m3_num(nav, LV_STYLE_PAD_ROW, ps_ui_m3_space(1), 0);
    ps_ui_m3_num(nav, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(1), 0);
    for (size_t i = 0; i < st->count; i++) {
        if (!ps_nav_build_item(nav, st, i)) {
            lv_obj_delete(nav);
            return NULL;
        }
    }
    ps_ui_m3_nav_set_selected(nav, 0);
    ps_nav_apply_layout(nav);
    return nav;
}

void ps_ui_m3_nav_set_layout(lv_obj_t *nav, ps_ui_m3_nav_layout_t layout) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st)
        return;
    st->adaptive = false;
    st->layout = layout;
    ps_nav_apply_layout(nav);
}

ps_ui_m3_nav_layout_t ps_ui_m3_nav_layout(const lv_obj_t *nav) {
    nav_state_t *st = nav ? lv_obj_get_user_data((lv_obj_t *)nav) : NULL;
    return st ? st->layout : PS_UI_M3_NAV_BAR;
}

void ps_ui_m3_nav_set_adaptive(lv_obj_t *nav, bool adaptive) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (st)
        st->adaptive = adaptive;
}

void ps_ui_m3_nav_set_selected(lv_obj_t *nav, int32_t index) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st || index < 0 || (size_t)index >= st->count)
        return;
    st->selected = index;
    for (size_t i = 0; i < st->count; i++)
        ps_nav_style_item(st, i, (int32_t)i == index);
    lv_obj_send_event(nav, LV_EVENT_VALUE_CHANGED, NULL);
}

int32_t ps_ui_m3_nav_selected(const lv_obj_t *nav) {
    nav_state_t *st = nav ? lv_obj_get_user_data((lv_obj_t *)nav) : NULL;
    return st ? st->selected : -1;
}

void ps_ui_m3_nav_refresh(lv_obj_t *nav) {
    if (nav)
        ps_nav_apply_layout(nav);
}

void ps_ui_m3_nav_set_icon_only(lv_obj_t *nav, bool icon_only) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st)
        return;
    st->icon_only = icon_only;
    for (size_t i = 0; i < st->count; i++) {
        lv_obj_t *btn = st->buttons[i];
        if (!btn)
            continue;
        ps_nav_apply_item_fonts(st, i, btn);
        lv_obj_set_height(btn, icon_only
                                   ? ps_ui_m3_scale_px(44)
                                   : (st->compact ? ps_ui_m3_scale_px(40) : ps_ui_m3_scale_px(56)));
    }
}

void ps_ui_m3_nav_set_compact(lv_obj_t *nav, bool compact) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st)
        return;
    st->compact = compact;
    st->labels_visible = !compact;
    ps_nav_apply_layout(nav);
    for (size_t i = 0; i < st->count; i++)
        ps_nav_style_item(st, i, (int32_t)i == st->selected);
}

void ps_ui_m3_nav_set_labels_visible(lv_obj_t *nav, bool visible) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st)
        return;
    st->labels_visible = visible;
    ps_nav_apply_layout(nav);
}

void ps_ui_m3_nav_set_change_cb(lv_obj_t *nav, lv_event_cb_t cb) {
    if (!nav || !cb)
        return;
    if (!lv_obj_add_event_cb(nav, cb, LV_EVENT_VALUE_CHANGED, NULL))
        return;
}

void ps_ui_m3_nav_set_item_fg_role(lv_obj_t *nav, size_t index, ps_ui_m3_role_t role) {
    nav_state_t *st = nav ? lv_obj_get_user_data(nav) : NULL;
    if (!st || index >= st->count || index >= PS_UI_M3_NAV_MAX_ITEMS)
        return;
    st->fg_override[index] = role < PS_UI_M3_ROLE_COUNT ? role : PS_UI_M3_ROLE_COUNT;
    ps_nav_style_item(st, index, (int32_t)index == st->selected);
}
