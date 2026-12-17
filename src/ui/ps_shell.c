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

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_pages.h"

static lv_obj_t *s_content;
static lv_obj_t *s_nav;
static lv_obj_t *s_status_banner;
static lv_obj_t *s_banner;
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

int32_t ps_shell_screen_count(void) {
    return PS_SCREEN_COUNT;
}

/* Runtime policy hides Dev until unlocked and hides Console when terminal is
 * disabled. Child index i maps to k_items[i] because m3e_nav creates one
 * direct button child per item. */
static void apply_policy_visibility(lv_obj_t *nav) {
    if (!nav)
        return;
    const ps_ui_model *model = ps_ui_model_get();
    bool dev_visible = model && model->dev_mode && ps_policy_allow_dev_mode();
    bool console_visible = ps_policy_allow_terminal();
    uint32_t count = lv_obj_get_child_count(nav);
    if (count > PS_SCREEN_COUNT)
        count = PS_SCREEN_COUNT;
    for (uint32_t i = 0; i < count; i++) {
        if (strcmp(k_items[i].label, "Dev") == 0) {
            m3e_nav_set_item_fg_role(nav, i, M3E_ROLE_WARNING);
            lv_obj_set_hidden(lv_obj_get_child(nav, (int32_t)i), !dev_visible);
        } else if (strcmp(k_items[i].label, "Console") == 0) {
            lv_obj_set_hidden(lv_obj_get_child(nav, (int32_t)i), !console_visible);
        }
    }
}

static void paint_nav(lv_obj_t *nav) {
    if (!nav)
        return;
    apply_policy_visibility(nav);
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
    if (!s_badge)
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(nav); i++) {
        lv_obj_t *btn = lv_obj_get_child(nav, (int32_t)i);
        if (strcmp(k_items[i].label, "System") != 0)
            continue;
        if (lv_obj_get_child_count(btn) == 2) {
            lv_obj_t *icon = lv_obj_get_child(btn, 0);
            lv_obj_t *dot = ps_ui_dot(btn, M3E_ROLE_WARNING, m3e_scale_px(8));
            /* Floating keeps the dot out of the button's flex column so it can
             * sit on the icon's top-right corner instead of pushing the label. */
            lv_obj_set_floating(dot, true);
            lv_obj_align_to(dot, icon, LV_ALIGN_TOP_RIGHT, m3e_scale_px(3), -m3e_scale_px(3));
        }
        break;
    }
}

static void nav_changed(lv_event_t *e) {
    (void)e;
    paint_nav(s_nav);
    if (s_suppress || !s_on_nav || !s_nav)
        return;
    int32_t selected = m3e_nav_selected(s_nav);
    const ps_ui_model *m = ps_ui_model_get();
    int32_t current = m ? m->active_screen : -1;
    s_suppress = true;
    /* Re-tap on the already-active tab returns immediately to that tab's
     * root; changing tabs preserves each tab's saved sub-tab/scroll memory. */
    if (selected >= 0 && selected == current)
        ps_ui_tab_root(selected);
    else
        s_on_nav(selected);
    s_suppress = false;
}

static void estop_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *model = ps_ui_model_get();
    if (model == NULL || model->link_state != PS_LINK_LIVE) {
        ps_modal_estop_offline(ps_ui_layer());
        return;
    }
    int32_t configured = model->estop_mode;
    ps_estop_mode mode = PS_ESTOP_PROMPT;
    if (configured == (int32_t)PS_ESTOP_SAFE)
        mode = PS_ESTOP_SAFE;
    else if (configured == (int32_t)PS_ESTOP_HARD)
        mode = PS_ESTOP_HARD;
    (void)ps_ui_intent_submit(ps_intent_estop(mode));
}

static void banner_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *m = ps_ui_model_get();
    int32_t from = m ? m->active_screen : -1;
    if (from >= 0 && from != PS_SCREEN_ID_system)
        ps_ui_nav_push(from, ps_ui_screen_subtab(from));
    ps_system_section_set(PS_SYS_RELIABILITY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
}

/* Stop-octagon glyph in the on-error role: a rounded square outline reads as
 * the classic E-STOP octagon without pulling in a bitmap font. */
static lv_obj_t *estop_glyph(lv_obj_t *parent) {
    lv_obj_t *oct = lv_obj_create(parent);
    lv_obj_set_size(oct, m3e_scale_px(16), m3e_scale_px(16));
    lv_obj_set_scrollable(oct, false);
    lv_obj_set_style_bg_opa(oct, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(oct, m3e_scale_px(2), 0);
    lv_obj_set_style_border_opa(oct, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(oct, m3e_color(M3E_ROLE_ON_ERROR), 0);
    lv_obj_set_style_radius(oct, m3e_scale_px(5), 0);
    lv_obj_set_style_pad_all(oct, 0, 0);
    return oct;
}

static lv_obj_t *build_estop(lv_obj_t *parent, bool full_width, bool narrow) {
    lv_obj_t *btn = m3e_button_create(parent, "", M3E_BUTTON_ESTOP);
    lv_obj_t *placeholder = lv_obj_get_child(btn, 0);
    if (placeholder)
        lv_obj_delete(placeholder);
    if (full_width)
        lv_obj_set_width(btn, LV_PCT(100));
    else
        lv_obj_set_size(btn, m3e_scale_px(96), m3e_scale_px(44));
    lv_obj_set_height(btn, narrow ? m3e_scale_px(36) : m3e_scale_px(44));
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(btn, 0, m3e_scale_px(1), 0);
    lv_obj_set_style_min_width(btn, 0, 0);
    lv_obj_set_style_min_height(btn, 0, 0);
    estop_glyph(btn);
    if (!narrow) {
        lv_obj_t *label = m3e_label_create(btn, "E-STOP", M3E_TEXT_LABEL, M3E_ROLE_ON_ERROR);
        ps_ui_text_font(label, &lv_font_montserrat_10);
    }
    lv_obj_set_style_radius(btn, m3e_scale_px(12), 0);
    lv_obj_add_event_cb(btn, estop_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_set_ext_click_area(btn, m3e_scale_px(4));
    return btn;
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
        m3e_nav_set_adaptive(s_nav, false);
        m3e_nav_set_layout(s_nav, M3E_NAV_RAIL);
        m3e_nav_set_compact(s_nav, s_labels);
        lv_obj_set_width(s_nav, LV_PCT(100));
        lv_obj_set_flex_grow(s_nav, 1);
        ps_ui_pad(s_nav, 0, m3e_scale_px(2), 0);
        m3e_nav_set_change_cb(s_nav, nav_changed);
        paint_nav(s_nav);
        s_estop = build_estop(side, true, s_tiny);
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

    s_status_banner = ps_ui_label(s_content, "", M3E_TEXT_LABEL, M3E_ROLE_ON_ERROR);
    lv_obj_set_hidden(s_status_banner, true);
    lv_obj_set_width(s_status_banner, LV_PCT(100));
    lv_obj_set_style_min_height(s_status_banner, narrow ? m3e_scale_px(32) : m3e_scale_px(36), 0);
    lv_obj_set_style_bg_opa(s_status_banner, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_status_banner, m3e_color(M3E_ROLE_ERROR), 0);
    lv_obj_set_style_pad_all(s_status_banner, m3e_space(1), 0);
    lv_obj_set_style_radius(s_status_banner, m3e_shape_radius(M3E_SHAPE_SM), 0);
    ps_ui_text_font(s_status_banner, narrow ? &lv_font_montserrat_10 : &lv_font_montserrat_12);
    lv_label_set_long_mode(s_status_banner, LV_LABEL_LONG_DOT);
    lv_obj_set_clickable(s_status_banner, true);
    lv_obj_set_ext_click_area(s_status_banner, m3e_scale_px(8));
    lv_obj_add_event_cb(s_status_banner, banner_pressed, LV_EVENT_CLICKED, NULL);

    s_banner = ps_ui_label(s_content, "", M3E_TEXT_LABEL, M3E_ROLE_ON_ERROR_CONTAINER);
    lv_obj_set_hidden(s_banner, true);
    lv_obj_set_width(s_banner, LV_PCT(100));
    lv_obj_set_style_min_height(s_banner, m3e_scale_px(48), 0);
    lv_obj_set_style_bg_opa(s_banner, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_banner, m3e_color(M3E_ROLE_ERROR_CONTAINER), 0);
    lv_obj_set_style_pad_all(s_banner, m3e_space(2), 0);
    lv_obj_set_style_radius(s_banner, m3e_shape_radius(M3E_SHAPE_SM), 0);
    lv_obj_set_clickable(s_banner, true);
    lv_obj_add_event_cb(s_banner, banner_pressed, LV_EVENT_CLICKED, NULL);

    if (bottom) {
        lv_obj_t *bottom_row = ps_ui_row(root);
        lv_obj_set_width(bottom_row, LV_PCT(100));
        lv_obj_set_height(bottom_row, m3e_scale_px(60));
        lv_obj_set_flex_align(bottom_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        s_nav = m3e_nav_create(bottom_row, k_items, PS_SCREEN_COUNT);
        m3e_nav_set_adaptive(s_nav, false);
        m3e_nav_set_layout(s_nav, M3E_NAV_BAR);
        lv_obj_set_flex_grow(s_nav, 1);
        m3e_nav_set_change_cb(s_nav, nav_changed);
        apply_policy_visibility(s_nav);
        s_estop = build_estop(bottom_row, false, false);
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

void ps_shell_status_banner(const char *text) {
    if (!s_status_banner)
        return;
    if (!text || !text[0]) {
        lv_label_set_text(s_status_banner, "");
        lv_obj_set_hidden(s_status_banner, true);
        return;
    }
    lv_label_set_text(s_status_banner, text);
    lv_obj_set_hidden(s_status_banner, false);
}

void ps_shell_banner(const char *text, bool error) {
    if (!s_banner)
        return;
    if (!text || !text[0]) {
        lv_obj_set_hidden(s_banner, true);
        return;
    }
    lv_label_set_text(s_banner, text);
    lv_obj_set_style_bg_color(
        s_banner, m3e_color(error ? M3E_ROLE_ERROR_CONTAINER : M3E_ROLE_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_text_color(
        s_banner, m3e_color(error ? M3E_ROLE_ON_ERROR_CONTAINER : M3E_ROLE_ON_PRIMARY_CONTAINER),
        0);
    lv_obj_set_hidden(s_banner, false);
}
