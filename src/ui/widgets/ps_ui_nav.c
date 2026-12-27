/* See ps_ui_nav.h. */
#include "ui/widgets/ps_ui_nav.h"

#include "m3_tpl_navigation_bar.h"
#include "m3_tpl_navigation_rail.h"
#include "ui/ps_ui_util.h"

typedef struct {
    lv_obj_t *button, *anchor, *text_icon, *image_icon, *label;
} nav_item_view_t;

typedef struct {
    ps_ui_m3_nav_item_t items[PS_UI_M3_NAV_MAX_ITEMS];
    ps_ui_m3_role_t fg_override[PS_UI_M3_NAV_MAX_ITEMS];
    m3_navigation_rail_item_t rail_items[PS_UI_M3_NAV_MAX_ITEMS];
    lv_obj_t *icons[PS_UI_M3_NAV_MAX_ITEMS];
    size_t indices[PS_UI_M3_NAV_MAX_ITEMS];
    union {
        m3_tpl_navigation_rail_state_t rail;
        m3_tpl_navigation_bar_state_t bar;
    } view;
    lv_obj_t *root;
    size_t count, visible_count, gated_count;
    uint32_t visible_mask;
    int32_t selected;
    ps_ui_m3_nav_layout_t layout, active_layout;
    bool adaptive, icon_only, compact, labels_visible, pending;
} nav_state_t;

static nav_state_t *nav_state(const lv_obj_t *nav) {
    return nav ? lv_obj_get_user_data((lv_obj_t *)nav) : NULL;
}

static nav_item_view_t nav_item_view(const nav_state_t *st, size_t slot) {
    if (st->active_layout == PS_UI_M3_NAV_BAR) {
        const m3_tpl_navigation_bar_slot_t *item = &st->view.bar.slots[slot];
        return (nav_item_view_t){item->root, item->icon, item->icon, item->glyph, item->label};
    }

    /* Each rail destination has an indicator containing the template's icon,
     * with the destination label alongside the indicator. */
    lv_obj_t *button = lv_obj_get_child(st->view.rail.destinations, (int32_t)slot);
    if (!button)
        return (nav_item_view_t){0};
    lv_obj_t *pill = lv_obj_get_child(button, 0);
    return (nav_item_view_t){button, pill, lv_obj_get_child_by_type(pill, 0, &lv_label_class),
                             lv_obj_get_child_by_type(pill, 0, &lv_image_class),
                             lv_obj_get_child_by_type(button, 0, &lv_label_class)};
}

static void nav_gate_press(lv_event_t *event) {
    if (!ps_ui_m3_motion_suspended())
        return;
    lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *button = lv_event_get_current_target(event);
    /* A ripple started before suspension still needs its release event. */
    if (code == LV_EVENT_PRESSED || ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) &&
                                     !lv_obj_has_state(button, LV_STATE_PRESSED)))
        lv_event_stop_processing(event);
}

static void nav_gate_new_items(nav_state_t *st) {
    size_t count = st->active_layout == PS_UI_M3_NAV_RAIL
                       ? lv_obj_get_child_count(st->view.rail.destinations)
                       : M3_NAVIGATION_BAR_MAX_ITEMS;
    for (size_t slot = st->gated_count; slot < count; slot++) {
        lv_obj_add_event_cb(nav_item_view(st, slot).button, nav_gate_press,
                            LV_EVENT_ALL | LV_EVENT_PREPROCESS, NULL);
    }
    st->gated_count = count;
}

static void nav_override_color(lv_obj_t *obj, lv_style_prop_t prop, ps_ui_m3_role_t role) {
    if (role < PS_UI_M3_ROLE_COUNT) {
        ps_ui_m3_role(obj, prop, role, LV_STATE_USER_1);
        lv_obj_add_state(obj, LV_STATE_USER_1);
    } else {
        lv_obj_remove_state(obj, LV_STATE_USER_1);
    }
}

static void nav_apply_colors(nav_state_t *st) {
    for (size_t slot = 0; slot < st->visible_count; slot++) {
        nav_item_view_t view = nav_item_view(st, slot);
        if (!view.button)
            continue;
        size_t index = st->indices[slot];
        ps_ui_m3_role_t role = st->fg_override[index];
        nav_override_color(view.text_icon, LV_STYLE_TEXT_COLOR, role);
        nav_override_color(view.image_icon, LV_STYLE_IMAGE_RECOLOR, role);
        nav_override_color(view.label, LV_STYLE_TEXT_COLOR, role);
        if (st->icons[slot]) {
            if (role == PS_UI_M3_ROLE_COUNT)
                role = (int32_t)index == st->selected ? PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER
                                                      : PS_UI_M3_ROLE_ON_SURFACE_VARIANT;
            ps_ui_m3_role(st->icons[slot], LV_STYLE_TEXT_COLOR, role, 0);
        }
    }
}

static void nav_style_items(nav_state_t *st) {
    bool rail = st->active_layout == PS_UI_M3_NAV_RAIL;
    bool labels = !st->icon_only && st->labels_visible;
    m3_density_t density = ps_ui_m3_context()->density;
    for (size_t slot = 0; slot < st->visible_count; slot++) {
        nav_item_view_t view = nav_item_view(st, slot);
        if (!view.button)
            continue;

        if (rail) {
            /* Keep these constraints in properties the template's resize handler
             * leaves alone. The panel remains scrollable on shorter displays. */
            int32_t row_dp = st->icon_only ? 44 : (st->compact ? 40 : 64);
            int32_t row_height = LV_MIN(ps_ui_m3_scale_px(row_dp), m3_dp(density, 64.0f));
            bool compact_label = st->compact && labels;
            const lv_font_t *font =
                ps_ui_m3_font_resolve(ps_ui_m3_font_base(st->compact ? 10 : 12));
            int32_t label_top = LV_MIN(ps_ui_m3_scale_px(st->compact ? 26 : 42),
                                       row_height - lv_font_get_line_height(font));
            ps_ui_m3_num(view.button, LV_STYLE_MAX_WIDTH, LV_PCT(100), 0);
            ps_ui_m3_num(view.button, LV_STYLE_MAX_HEIGHT, row_height, 0);
            ps_ui_m3_num(view.anchor, LV_STYLE_MAX_WIDTH, LV_PCT(100), 0);
            ps_ui_m3_num(view.anchor, LV_STYLE_MAX_HEIGHT,
                         ps_ui_m3_scale_px(compact_label ? 24 : 32), 0);
            ps_ui_m3_num(view.anchor, LV_STYLE_TRANSLATE_Y,
                         ps_ui_m3_scale_px(compact_label ? 2 : 4) - m3_dp(density, 4.0f), 0);
            ps_ui_m3_num(view.label, LV_STYLE_MAX_WIDTH, LV_PCT(100), 0);
            ps_ui_m3_num(view.label, LV_STYLE_TRANSLATE_Y, label_top - m3_dp(density, 42.0f), 0);
            ps_ui_m3_ptr(view.label, LV_STYLE_TEXT_FONT, font, 0);
        }
        lv_obj_set_ext_click_area(view.button, ps_ui_m3_scale_px(4));

        ps_ui_m3_icon_id_t id = st->items[st->indices[slot]].icon;
        if (id != PS_UI_M3_ICON_NONE && !st->icons[slot]) {
            st->icons[slot] = ps_ui_m3_icon_create(view.anchor, id, ps_ui_m3_scale_px(20),
                                                   PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
            if (st->icons[slot])
                lv_obj_center(st->icons[slot]);
        }
    }
    nav_apply_colors(st);
}

static void nav_activate(size_t slot, void *user) {
    lv_obj_t *nav = user;
    nav_state_t *st = nav_state(nav);
    if (slot >= st->visible_count)
        return;
    st->selected = (int32_t)st->indices[slot];
    nav_apply_colors(st);
    lv_obj_send_event(nav, LV_EVENT_VALUE_CHANGED, NULL);
}

static void nav_bar_activate(void *user, unsigned slot) {
    nav_activate(slot, user);
}

static void nav_destroy_template(nav_state_t *st) {
    if (!st->root)
        return;
    if (st->active_layout == PS_UI_M3_NAV_RAIL) {
        ps_ui_m3_untrack_timer(st->view.rail.clock);
        m3_tpl_navigation_rail_destroy(&st->view.rail);
    } else {
        ps_ui_m3_untrack_timer(st->view.bar.clock);
        m3_tpl_navigation_bar_destroy(&st->view.bar);
    }
    st->root = NULL;
    st->gated_count = 0;
    for (size_t i = 0; i < PS_UI_M3_NAV_MAX_ITEMS; i++)
        st->icons[i] = NULL;
}

static void nav_sync(lv_obj_t *nav, nav_state_t *st) {
    if (st->active_layout != st->layout)
        nav_destroy_template(st);
    st->active_layout = st->layout;
    const m3_context_t *ctx = ps_ui_m3_context();
    bool labels = !st->icon_only && st->labels_visible;
    int selected = M3_NAVIGATION_BAR_NO_SELECTION;
    m3_tpl_navigation_bar_cfg_t bar = {
        .count = (unsigned)st->visible_count,
        .show_labels = labels,
        .activate = nav_bar_activate,
        .user = nav,
    };
    for (size_t slot = 0; slot < st->visible_count; slot++) {
        size_t index = st->indices[slot];
        const ps_ui_m3_nav_item_t *item = &st->items[index];
        /* Reserve the template's icon slot for PicoScreen's vector icon. */
        const char *icon = item->icon == PS_UI_M3_ICON_NONE ? item->symbol : " ";
        if (st->layout == PS_UI_M3_NAV_RAIL)
            st->rail_items[slot] =
                (m3_navigation_rail_item_t){.label = labels ? item->label : "", .icon = icon};
        else
            bar.items[slot] = (m3_tpl_navigation_bar_item_t){.label = item->label, .icon = icon};
        if ((int32_t)index == st->selected)
            selected = (int)slot;
    }

    if (st->layout == PS_UI_M3_NAV_RAIL) {
        m3_tpl_navigation_rail_state_t *rail = &st->view.rail;
        m3_tpl_navigation_rail_cfg_t cfg = {
            .items = st->rail_items,
            .item_count = st->visible_count,
            .selected = selected < 0 ? SIZE_MAX : (size_t)selected,
            .activate = nav_activate,
            .user = nav,
            .narrow = true,
        };
        if (st->root) {
            m3_tpl_navigation_rail_sync(rail, &cfg);
        } else {
            st->root = m3_tpl_navigation_rail_create(nav, ctx, rail, &cfg);
            if (!st->root)
                return;
            ps_ui_m3_track_timer(rail->clock);
            /* PicoScreen has no expanded drawer or rail FAB. */
            lv_obj_set_hidden(lv_obj_get_child(rail->panel, 0), true);
            ps_ui_m3_num(st->root, LV_STYLE_MAX_WIDTH, LV_PCT(100), 0);
            ps_ui_m3_num(rail->panel, LV_STYLE_MAX_WIDTH, LV_PCT(100), 0);
            ps_ui_m3_num(rail->panel, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
        }
        ps_ui_m3_num(rail->destinations, LV_STYLE_PAD_ROW, st->compact ? 0 : ps_ui_m3_space(1), 0);
    } else {
        bar.selected = selected;
        if (st->root) {
            m3_tpl_navigation_bar_sync(&st->view.bar, &bar);
        } else {
            st->root = m3_tpl_navigation_bar_create(nav, ctx, &st->view.bar, &bar);
            if (!st->root)
                return;
            ps_ui_m3_track_timer(st->view.bar.clock);
        }
    }
    nav_gate_new_items(st);
    nav_style_items(st);
}

static ps_ui_m3_nav_layout_t nav_layout_for(const nav_state_t *st, ps_ui_m3_nav_layout_t layout) {
    return st->count > M3_NAVIGATION_BAR_MAX_ITEMS ? PS_UI_M3_NAV_RAIL : layout;
}

static void nav_sync_async(void *user) {
    lv_obj_t *nav = user;
    nav_state_t *st = nav_state(nav);
    st->pending = false;
    if (st->layout != st->active_layout)
        nav_sync(nav, st);
}

static void nav_size_event(lv_event_t *event) {
    lv_obj_t *nav = lv_event_get_current_target(event);
    nav_state_t *st = nav_state(nav);
    if (!st->adaptive)
        return;
    int32_t width = lv_obj_get_width(nav);
    int32_t height = lv_obj_get_height(nav);
    if (width <= 0 || height <= 0)
        return;
    st->layout = nav_layout_for(st, height > width ? PS_UI_M3_NAV_RAIL : PS_UI_M3_NAV_BAR);
    if (st->layout != st->active_layout && !st->pending)
        st->pending = lv_async_call(nav_sync_async, nav) == LV_RESULT_OK;
}

static void nav_delete_event(lv_event_t *event) {
    lv_obj_t *nav = lv_event_get_current_target(event);
    nav_state_t *st = nav_state(nav);
    if (st->pending)
        lv_async_call_cancel(nav_sync_async, nav);
    nav_destroy_template(st);
    lv_free(st);
}

lv_obj_t *ps_ui_m3_nav_create(lv_obj_t *parent, const ps_ui_m3_nav_item_t *items, size_t count) {
    if (!parent)
        return NULL;
    lv_obj_t *nav = lv_obj_create(parent);
    if (!nav)
        return NULL;
    nav_state_t *st = lv_malloc_zeroed(sizeof(*st));
    if (!st || !lv_obj_add_event_cb(nav, nav_delete_event, LV_EVENT_DELETE, NULL)) {
        lv_free(st);
        lv_obj_delete(nav);
        return NULL;
    }
    lv_obj_set_user_data(nav, st);
    if (!lv_obj_add_event_cb(nav, nav_size_event, LV_EVENT_SIZE_CHANGED, NULL)) {
        lv_obj_delete(nav);
        return NULL;
    }
    st->count = items ? LV_MIN(count, PS_UI_M3_NAV_MAX_ITEMS) : 0;
    st->visible_count = st->count;
    st->visible_mask = (1u << st->count) - 1u;
    st->adaptive = true;
    st->labels_visible = true;
    st->layout = nav_layout_for(st, PS_UI_M3_NAV_BAR);
    for (size_t i = 0; i < st->count; i++) {
        st->items[i] = items[i];
        st->indices[i] = i;
        st->fg_override[i] = PS_UI_M3_ROLE_COUNT;
    }
    lv_obj_set_scrollable(nav, false);
    lv_obj_set_size(nav, LV_PCT(100), m3_dp(ps_ui_m3_context()->density, 64.0f));
    ps_ui_m3_num(nav, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(nav, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_pad(nav, 0, 0, 0);
    nav_sync(nav, st);
    if (!st->root) {
        lv_obj_delete(nav);
        return NULL;
    }
    return nav;
}

void ps_ui_m3_nav_set_layout(lv_obj_t *nav, ps_ui_m3_nav_layout_t layout) {
    nav_state_t *st = nav_state(nav);
    if (st) {
        st->adaptive = false;
        st->layout = nav_layout_for(st, layout);
        if (!st->root || st->layout != st->active_layout)
            nav_sync(nav, st);
    }
}

ps_ui_m3_nav_layout_t ps_ui_m3_nav_layout(const lv_obj_t *nav) {
    const nav_state_t *st = nav_state(nav);
    return st ? st->layout : PS_UI_M3_NAV_BAR;
}

void ps_ui_m3_nav_set_adaptive(lv_obj_t *nav, bool adaptive) {
    nav_state_t *st = nav_state(nav);
    if (st)
        st->adaptive = adaptive;
}

void ps_ui_m3_nav_set_selected(lv_obj_t *nav, int32_t index) {
    nav_state_t *st = nav_state(nav);
    if (!st || index < 0 || (size_t)index >= st->count)
        return;
    if (st->selected != index) {
        st->selected = index;
        nav_sync(nav, st);
    }
    lv_obj_send_event(nav, LV_EVENT_VALUE_CHANGED, NULL);
}

int32_t ps_ui_m3_nav_selected(const lv_obj_t *nav) {
    const nav_state_t *st = nav_state(nav);
    return st ? st->selected : -1;
}

void ps_ui_m3_nav_refresh(lv_obj_t *nav) {
    nav_state_t *st = nav_state(nav);
    if (st)
        nav_sync(nav, st);
}

void ps_ui_m3_nav_set_icon_only(lv_obj_t *nav, bool icon_only) {
    nav_state_t *st = nav_state(nav);
    if (st && st->icon_only != icon_only) {
        st->icon_only = icon_only;
        nav_sync(nav, st);
    }
}

void ps_ui_m3_nav_set_compact(lv_obj_t *nav, bool compact) {
    nav_state_t *st = nav_state(nav);
    if (st && (st->compact != compact || st->labels_visible == compact)) {
        st->compact = compact;
        st->labels_visible = !compact;
        nav_sync(nav, st);
    }
}

void ps_ui_m3_nav_set_labels_visible(lv_obj_t *nav, bool visible) {
    nav_state_t *st = nav_state(nav);
    if (st && st->labels_visible != visible) {
        st->labels_visible = visible;
        nav_sync(nav, st);
    }
}

void ps_ui_m3_nav_set_change_cb(lv_obj_t *nav, lv_event_cb_t cb) {
    if (nav && cb)
        lv_obj_add_event_cb(nav, cb, LV_EVENT_VALUE_CHANGED, NULL);
}

void ps_ui_m3_nav_set_item_fg_role(lv_obj_t *nav, size_t index, ps_ui_m3_role_t role) {
    nav_state_t *st = nav_state(nav);
    if (st && index < st->count) {
        st->fg_override[index] = role < PS_UI_M3_ROLE_COUNT ? role : PS_UI_M3_ROLE_COUNT;
        if (st->root)
            nav_apply_colors(st);
    }
}

void ps_ui_m3_nav_set_visible_mask(lv_obj_t *nav, uint32_t mask) {
    nav_state_t *st = nav_state(nav);
    if (!st)
        return;
    mask &= (1u << st->count) - 1u;
    if (st->visible_mask == mask)
        return;
    for (size_t i = 0; i < st->visible_count; i++) {
        if (st->icons[i])
            lv_obj_delete(st->icons[i]);
        st->icons[i] = NULL;
    }
    st->visible_mask = mask;
    st->visible_count = 0;
    for (size_t i = 0; i < st->count; i++) {
        if (mask & (1u << i))
            st->indices[st->visible_count++] = i;
    }
    nav_sync(nav, st);
}

lv_obj_t *ps_ui_m3_nav_item_icon_anchor(const lv_obj_t *nav, size_t index) {
    const nav_state_t *st = nav_state(nav);
    if (st && st->root) {
        for (size_t slot = 0; slot < st->visible_count; slot++) {
            if (st->indices[slot] == index)
                return nav_item_view(st, slot).anchor;
        }
    }
    return NULL;
}
