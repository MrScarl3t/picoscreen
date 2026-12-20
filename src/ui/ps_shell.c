/*
 * Purpose: Implements adaptive rail/bar shell, E-STOP, banners, and USB banner slot.
 * Ownership: Static chrome pointers owned by this module; rebuilt per screen.
 * Threading: Single UI thread only.
 * Lifetime: LVGL-owned objects; banner slots use static label/container objects.
 * Related: ui/ps_shell.h, ui/ps_usb_banner.c, ui/screens.def, libs/m3e/m3e_nav.h
 */
#include "ui/ps_shell.h"

#include <string.h>

#include "config/ps_policy.h"
#include "core/ps_intent.h"

#include "m3e/m3e_button.h"
#include "m3e/m3e_icon.h"
#include "m3e/m3e_nav.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_shell_banners.h"
#include "ui/ps_shell_estop.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_pages.h"

static lv_obj_t *s_content;
static lv_obj_t *s_nav;
static lv_obj_t *s_usb_slot;
static lv_obj_t *s_estop;
static ps_shell_nav_cb s_on_nav;
static bool s_suppress;
static bool s_labels;
static bool s_badge;
static bool s_tiny;

static const m3e_nav_item_t k_items[] = {
#define X(id, icon, title, symbol, guard, tier) {symbol, title, icon},
#include "ui/screens.def"
#undef X
};

#define PS_SCREEN_COUNT ((int32_t)(sizeof(k_items) / sizeof(k_items[0])))
static void apply_policy_visibility(lv_obj_t *nav) {
    if (!nav)
        return;
    uint32_t count = lv_obj_get_child_count(nav);
    if (count > PS_SCREEN_COUNT)
        count = PS_SCREEN_COUNT;
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_set_hidden(lv_obj_get_child(nav, (int32_t)i), !ps_ui_screen_eligible((int32_t)i));
    }
}

static void paint_nav(lv_obj_t *nav) {
    if (!nav)
        return;
    apply_policy_visibility(nav);
#if !PS_OEM_LOCK_DEV
    m3e_nav_set_item_fg_role(nav, PS_SCREEN_ID_dev, M3E_ROLE_WARNING);
#endif
    if (s_tiny) {
        ps_ui_pad(nav, m3e_scale_px(4), m3e_scale_px(2), 0);
        for (uint32_t i = 0; i < lv_obj_get_child_count(nav); i++) {
            lv_obj_t *btn = lv_obj_get_child(nav, (int32_t)i);
            lv_obj_set_width(btn, LV_PCT(100));
            lv_obj_set_height(btn, m3e_scale_px(40));
            lv_obj_set_style_min_height(btn, 0, 0);
            lv_obj_set_style_pad_hor(btn, 0, 0);
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(nav); i++) {
        lv_obj_t *btn = lv_obj_get_child(nav, (int32_t)i);
        if (i != PS_SCREEN_ID_system)
            continue;
        if (!s_badge) {
            while (lv_obj_get_child_count(btn) > 2)
                lv_obj_delete(lv_obj_get_child(btn, 2));
            break;
        }
        if (lv_obj_get_child_count(btn) == 2) {
            lv_obj_t *icon = lv_obj_get_child(btn, 0);
            lv_obj_t *dot = ps_ui_dot(btn, M3E_ROLE_WARNING, m3e_scale_px(8));
            lv_obj_set_clickable(dot, false);
            lv_obj_set_event_bubble(dot, true);
            /* Floating keeps the dot out of the button's flex column so it can
             * sit on the icon's top-right corner instead of pushing the label. */
            lv_obj_set_floating(dot, true);
            lv_obj_align_to(dot, icon, LV_ALIGN_TOP_RIGHT, m3e_scale_px(3), -m3e_scale_px(3));
        }
        break;
    }
}

void ps_shell_sync_model(const ps_ui_model *model) {
    bool badge = model && model->alert_count > 0;
    if (badge == s_badge) {
        apply_policy_visibility(s_nav);
        return;
    }
    s_badge = badge;
    paint_nav(s_nav);
}

static void nav_deleted(lv_event_t *e) {
    if (lv_event_get_current_target(e) == s_nav)
        s_nav = NULL;
}

static void nav_changed(lv_event_t *e) {
    (void)e;
    paint_nav(s_nav);
    if (s_suppress || !s_on_nav || !s_nav)
        return;
    int32_t selected = m3e_nav_selected(s_nav);
    s_suppress = true;
    s_on_nav(selected);
    s_suppress = false;
}

void ps_shell_build(lv_obj_t *parent, const ps_ui_model *model, ps_breakpoint bp,
                    ps_shell_nav_cb on_nav) {
    (void)bp;
    s_on_nav = on_nav;
    s_usb_slot = NULL;
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = m3e_panel_dp(lv_display_get_horizontal_resolution(disp));
    int32_t disp_h = m3e_panel_dp(lv_display_get_vertical_resolution(disp));
    bool bottom = disp_h > disp_w;
    bool narrow = disp_w <= 480 && disp_h <= 320;
    s_labels = !narrow;
    s_tiny = narrow;
    s_badge = model && model->alert_count > 0;

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(root, false);
    lv_obj_set_flex_flow(root, bottom ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_remove_local_style_prop(root, LV_STYLE_BG_COLOR, 0);
    lv_obj_remove_local_style_prop(root, LV_STYLE_BG_OPA, 0);
    m3e_style_apply_fill(root, M3E_ROLE_SURFACE);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_radius(root, 0, 0);
    ps_ui_pad(root, 0, 0, 0);

    int32_t edge = narrow ? m3e_scale_px(6) : m3e_scale_px(10);
    if (!bottom) {
        lv_obj_t *side = ps_ui_col(root);
        lv_obj_set_size(side, narrow ? m3e_scale_px(44) : m3e_scale_px(74), LV_PCT(100));
        lv_obj_set_flex_grow(side, 0);
        lv_obj_set_flex_align(side, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BG_COLOR, 0);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BG_OPA, 0);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BORDER_COLOR, 0);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BORDER_OPA, 0);
        lv_obj_remove_local_style_prop(side, LV_STYLE_BORDER_WIDTH, 0);
        m3e_style_apply_fill(side, M3E_ROLE_SURFACE_LOW);
        m3e_style_apply_outline(side, M3E_ROLE_OUTLINE_VARIANT);
        lv_obj_set_style_border_side(side, LV_BORDER_SIDE_RIGHT, 0);
        lv_obj_set_style_radius(side, 0, 0);
        ps_ui_pad(side, m3e_scale_px(3), m3e_scale_px(2), 0);

        s_nav = m3e_nav_create(side, k_items, PS_SCREEN_COUNT);
        if (s_nav) {
            m3e_nav_set_adaptive(s_nav, false);
            m3e_nav_set_layout(s_nav, M3E_NAV_RAIL);
            m3e_nav_set_compact(s_nav, s_labels);
            lv_obj_set_width(s_nav, LV_PCT(100));
            lv_obj_set_flex_grow(s_nav, 1);
            ps_ui_pad(s_nav, 0, m3e_scale_px(2), 0);
            lv_obj_add_event_cb(s_nav, nav_deleted, LV_EVENT_DELETE, NULL);
            m3e_nav_set_change_cb(s_nav, nav_changed);
            paint_nav(s_nav);
        }
        s_estop = ps_shell_build_estop(side, true, s_tiny);
    }

    s_content = ps_ui_col(root);
    lv_obj_remove_local_style_prop(s_content, LV_STYLE_BG_COLOR, 0);
    lv_obj_remove_local_style_prop(s_content, LV_STYLE_BG_OPA, 0);
    m3e_style_apply_fill(s_content, M3E_ROLE_SURFACE);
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
        lv_obj_set_height(bottom_row, m3e_scale_px(60));
        lv_obj_set_flex_align(bottom_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        s_nav = m3e_nav_create(bottom_row, k_items, PS_SCREEN_COUNT);
        if (s_nav) {
            m3e_nav_set_adaptive(s_nav, false);
            m3e_nav_set_layout(s_nav, M3E_NAV_BAR);
            lv_obj_set_flex_grow(s_nav, 1);
            lv_obj_add_event_cb(s_nav, nav_deleted, LV_EVENT_DELETE, NULL);
            m3e_nav_set_change_cb(s_nav, nav_changed);
            paint_nav(s_nav);
        }
        s_estop = ps_shell_build_estop(bottom_row, false, false);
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
    if (!s_nav || m3e_nav_selected(s_nav) == index)
        return;
    s_suppress = true;
    m3e_nav_set_selected(s_nav, index);
    s_suppress = false;
}
