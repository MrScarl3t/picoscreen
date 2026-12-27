/*
 * Purpose: Implements adaptive rail/bar shell, top app bars, E-STOP, and banner slots.
 * Ownership: Static chrome pointers owned by this module; rebuilt per screen.
 * Threading: Single UI thread only.
 * Lifetime: LVGL-owned objects; app bar state is freed with its widget.
 * Related: ui/ps_shell.h, ui/ps_usb_banner.c, ui/screens.def, ui/widgets/ps_ui_nav.h
 */
#include "ui/ps_shell.h"

#include "config/ps_policy.h"
#include "core/ps_intent.h"
#include "m3_tpl_navigation_bar.h"
#include "m3_tpl_top_app_bar.h"

#include "ui/ps_shell_banners.h"
#include "ui/ps_shell_estop.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

static lv_obj_t *s_content;
static lv_obj_t *s_nav;
static lv_obj_t *s_usb_slot;
static lv_obj_t *s_alert_dot;
static ps_shell_nav_cb s_on_nav;
static bool s_suppress;

static void paint_nav(lv_obj_t *nav, bool has_alerts) {
    if (!nav)
        return;
    uint32_t mask = 0;
    for (int32_t i = 0; i < PS_SCREEN_ID_COUNT; i++) {
        if (ps_ui_screen_eligible(i))
            mask |= 1u << i;
    }
    ps_ui_m3_nav_set_visible_mask(nav, mask);
    lv_obj_t *anchor = has_alerts ? ps_ui_m3_nav_item_icon_anchor(nav, PS_SCREEN_ID_system) : NULL;
    if (s_alert_dot && lv_obj_get_parent(s_alert_dot) != anchor)
        lv_obj_delete(s_alert_dot);
    if (anchor && !s_alert_dot) {
        s_alert_dot = ps_ui_status_badge(anchor, true, 0);
        if (!s_alert_dot)
            return;
        lv_obj_null_on_delete(&s_alert_dot);
        int32_t size = ps_ui_m3_scale_px(8);
        lv_obj_set_size(s_alert_dot, size, size);
        /* The rail indicator clips its corners. Keep the dot within the anchor. */
        int32_t inset = ps_ui_m3_scale_px(4);
        lv_obj_set_ignore_layout(s_alert_dot, true);
        lv_obj_align(s_alert_dot, LV_ALIGN_TOP_RIGHT, -inset, inset);
    }
    if (s_alert_dot)
        lv_obj_move_foreground(s_alert_dot);
}

void ps_shell_sync_model(const ps_ui_model *model) {
    paint_nav(s_nav, model && model->alert_count > 0);
}

static void nav_deleted(lv_event_t *e) {
    if (lv_event_get_current_target(e) == s_nav)
        s_nav = NULL;
}

static void nav_changed(lv_event_t *e) {
    (void)e;
    if (s_suppress || !s_on_nav || !s_nav)
        return;
    int32_t selected = ps_ui_m3_nav_selected(s_nav);
    s_suppress = true;
    s_on_nav(selected);
    s_suppress = false;
}

static void top_app_bar_untrack(lv_event_t *e) {
    m3_tpl_top_app_bar_state_t *state = lv_event_get_user_data(e);
    ps_ui_m3_untrack_timer(state->clock);
}

static void top_app_bar_deleted(lv_event_t *e) {
    m3_tpl_top_app_bar_state_t *state = lv_event_get_user_data(e);
    /* The template's earlier delete callback clears its root and timer. */
    m3_tpl_top_app_bar_destroy(state);
    lv_free(state);
}

static void top_app_bar_gate_motion(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST)
        return;
    m3_top_app_bar_control_t *control = lv_event_get_user_data(e);
    if (ps_ui_m3_motion_suspended() && (code == LV_EVENT_PRESSED || !control->ripple.active))
        lv_event_stop_processing(e);
}

lv_obj_t *ps_shell_top_app_bar(lv_obj_t *parent, const char *title, void (*back)(void *),
                               void *user) {
    m3_tpl_top_app_bar_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    const m3_tpl_top_app_bar_cfg_t cfg = {
        .variant = M3_TOP_APP_BAR_SMALL,
        .title = title,
        .navigation = {back ? M3_TOP_APP_BAR_ICON_BACK : M3_TOP_APP_BAR_ICON_NONE, back, user},
    };
    lv_obj_t *bar = m3_tpl_top_app_bar_create(parent, ps_ui_m3_context(), state, &cfg);
    if (!bar ||
        !lv_obj_add_event_cb(bar, top_app_bar_untrack, LV_EVENT_DELETE | LV_EVENT_PREPROCESS,
                             state) ||
        !lv_obj_add_event_cb(bar, top_app_bar_deleted, LV_EVENT_DELETE, state)) {
        m3_tpl_top_app_bar_destroy(state);
        lv_free(state);
        return NULL;
    }
    ps_ui_m3_track_timer(state->clock);
    if (back) {
        lv_obj_add_event_cb(state->navigation.hit, top_app_bar_gate_motion,
                            LV_EVENT_ALL | LV_EVENT_PREPROCESS, &state->navigation);
        lv_group_t *group = lv_group_get_default();
        if (group)
            lv_group_add_obj(group, state->navigation.hit);
    }
    return bar;
}

void ps_shell_build(lv_obj_t *parent, const ps_ui_model *model, ps_breakpoint bp,
                    ps_shell_nav_cb on_nav) {
    (void)bp;
    s_on_nav = on_nav;
    s_usb_slot = NULL;
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = ps_ui_m3_panel_dp(lv_display_get_horizontal_resolution(disp));
    int32_t disp_h = ps_ui_m3_panel_dp(lv_display_get_vertical_resolution(disp));
    bool bottom = disp_h > disp_w && (int)PS_SCREEN_ID_COUNT <= M3_NAVIGATION_BAR_MAX_ITEMS;
    bool narrow = disp_w <= 480 && disp_h <= 320;
    bool compact = disp_h <= 320;
    const ps_ui_m3_nav_item_t items[] = {
#define X(id, icon, title, symbol, guard, tier) \
    {symbol, PS_TR(nav_##id, model ? model->language : 0), icon},
#include "ui/screens.def"
#undef X
    };

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(root, false);
    lv_obj_set_flex_flow(root, bottom ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_remove_local_style_prop(root, LV_STYLE_BG_COLOR, 0);
    lv_obj_remove_local_style_prop(root, LV_STYLE_BG_OPA, 0);
    ps_ui_m3_style_apply_fill(root, PS_UI_M3_ROLE_SURFACE);
    ps_ui_m3_num(root, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(root, LV_STYLE_RADIUS, 0, 0);
    ps_ui_pad(root, 0, 0, 0);

    int32_t edge = narrow ? ps_ui_m3_scale_px(6) : ps_ui_m3_scale_px(10);
    int32_t nav_padding = ps_ui_m3_scale_px(4);
    if (!bottom) {
        lv_obj_t *side = ps_ui_col(root);
        lv_obj_set_size(side, narrow ? ps_ui_m3_scale_px(44) : ps_ui_m3_scale_px(72), LV_PCT(100));
        lv_obj_set_flex_grow(side, 0);
        lv_obj_set_flex_align(side, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BG_COLOR, 0);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BG_OPA, 0);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BORDER_COLOR, 0);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BORDER_OPA, 0);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BORDER_WIDTH, 0);
        ps_ui_m3_style_apply_fill(side, PS_UI_M3_ROLE_SURFACE_LOW);
        ps_ui_m3_style_apply_outline(side, PS_UI_M3_ROLE_OUTLINE_VARIANT);
        ps_ui_m3_num(side, LV_STYLE_BORDER_SIDE, LV_BORDER_SIDE_RIGHT, 0);
        ps_ui_m3_num(side, LV_STYLE_RADIUS, 0, 0);
        ps_ui_pad(side, nav_padding, nav_padding, 0);

        s_nav = ps_ui_m3_nav_create(side, items, PS_SCREEN_ID_COUNT);
        if (s_nav) {
            ps_ui_m3_nav_set_layout(s_nav, PS_UI_M3_NAV_RAIL);
            ps_ui_m3_nav_set_compact(s_nav, compact);
            ps_ui_m3_nav_set_icon_only(s_nav, narrow);
            ps_ui_m3_nav_set_labels_visible(s_nav, !narrow);
            lv_obj_set_width(s_nav, LV_PCT(100));
            lv_obj_set_flex_grow(s_nav, 1);
            lv_obj_add_event_cb(s_nav, nav_deleted, LV_EVENT_DELETE, NULL);
            ps_ui_m3_nav_set_change_cb(s_nav, nav_changed);
            ps_shell_sync_model(model);
        }
        ps_shell_build_estop(side, true, narrow);
    }

    s_content = ps_ui_col(root);
    lv_obj_remove_local_style_prop(s_content, LV_STYLE_BG_COLOR, 0);
    lv_obj_remove_local_style_prop(s_content, LV_STYLE_BG_OPA, 0);
    ps_ui_m3_style_apply_fill(s_content, PS_UI_M3_ROLE_SURFACE);
    lv_obj_set_flex_grow(s_content, 1);
    if (bottom) {
        lv_obj_set_width(s_content, LV_PCT(100));
        lv_obj_set_height(s_content, 0);
    } else {
        lv_obj_set_width(s_content, 0);
        lv_obj_set_height(s_content, LV_PCT(100));
    }
    lv_obj_set_flex_align(s_content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_pad(s_content, edge, 0, 0);

    ps_shell_banners_build(s_content, narrow);

    if (bottom) {
        lv_obj_t *bottom_row = ps_ui_row(root);
        lv_obj_set_width(bottom_row, LV_PCT(100));
        lv_obj_set_height(bottom_row, m3_dp(ps_ui_m3_context()->density, 64.0f) + 2 * nav_padding);
        ps_ui_pad(bottom_row, nav_padding, 0, nav_padding);
        lv_obj_set_flex_align(bottom_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        s_nav = ps_ui_m3_nav_create(bottom_row, items, PS_SCREEN_ID_COUNT);
        if (s_nav) {
            ps_ui_m3_nav_set_layout(s_nav, PS_UI_M3_NAV_BAR);
            lv_obj_set_flex_grow(s_nav, 1);
            lv_obj_add_event_cb(s_nav, nav_deleted, LV_EVENT_DELETE, NULL);
            ps_ui_m3_nav_set_change_cb(s_nav, nav_changed);
            ps_shell_sync_model(model);
        }
        ps_shell_build_estop(bottom_row, false, false);
    }
}

lv_obj_t *ps_shell_content(void) {
    return s_content;
}

lv_obj_t *ps_shell_usb_slot(void) {
    return s_usb_slot;
}

lv_obj_t *ps_shell_usb_slot_open(void) {
    if (!s_content)
        return NULL;
    if (s_usb_slot)
        return s_usb_slot;
    /* Created before the active screen page so flex layout reserves height
     * and pushes the page down instead of layering over its controls. */
    s_usb_slot = ps_ui_col(s_content);
    lv_obj_set_width(s_usb_slot, LV_PCT(100));
    ps_ui_pad(s_usb_slot, 0, 0, 0);
    lv_obj_move_to_index(s_usb_slot, 2);
    return s_usb_slot;
}

void ps_shell_usb_slot_close(void) {
    if (!s_usb_slot)
        return;
    lv_obj_t *slot = s_usb_slot;
    s_usb_slot = NULL;
    lv_obj_delete(slot);
}

void ps_shell_set_selected(int32_t index) {
    if (!s_nav || ps_ui_m3_nav_selected(s_nav) == index)
        return;
    s_suppress = true;
    ps_ui_m3_nav_set_selected(s_nav, index);
    s_suppress = false;
}
