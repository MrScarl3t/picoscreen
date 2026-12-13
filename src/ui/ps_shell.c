/*
 * Purpose: Implements the adaptive rail/bar shell, E-STOP, and banner layer.
 * Ownership: Static chrome pointers owned by this module; rebuilt per screen.
 * Threading: Single UI thread only.
 * Lifetime: LVGL-owned objects; banner uses a static label object.
 * Related: ui/ps_shell.h, ui/screens.def, libs/m3e/m3e_nav.h
 */
#include "ui/ps_shell.h"

#include <string.h>

#include "core/ps_intent.h"

#include "m3e/m3e_button.h"
#include "m3e/m3e_nav.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static lv_obj_t *s_content;
static lv_obj_t *s_nav;
static lv_obj_t *s_banner;
static lv_obj_t *s_estop;
static ps_shell_nav_cb s_on_nav;
static bool s_suppress;
static bool s_labels;
static bool s_badge;
static bool s_tiny;

static const m3e_nav_item_t k_items[] = {
#define X(id, title, symbol, guard, tier) {symbol, title},
#include "ui/screens.def"
#undef X
};

#define PS_SCREEN_COUNT ((int32_t)(sizeof(k_items) / sizeof(k_items[0])))

int32_t ps_shell_screen_count(void) {
    return PS_SCREEN_COUNT;
}

static void paint_nav(lv_obj_t *nav) {
    if (!nav)
        return;
    if (s_tiny) {
        ps_ui_pad(nav, 4, 2, 0);
        for (uint32_t i = 0; i < lv_obj_get_child_count(nav); i++) {
            lv_obj_t *btn = lv_obj_get_child(nav, (int32_t)i);
            lv_obj_set_width(btn, 44);
            lv_obj_set_height(btn, 34);
            lv_obj_set_style_min_height(btn, 34, 0);
        }
    }
    if (!s_badge)
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(nav); i++) {
        lv_obj_t *btn = lv_obj_get_child(nav, (int32_t)i);
        if (strcmp(k_items[i].label, "System") != 0)
            continue;
        if (lv_obj_get_child_count(btn) == 2) {
            lv_obj_t *dot = ps_ui_dot(btn, M3E_ROLE_WARNING, 6);
            lv_obj_align(dot, LV_ALIGN_TOP_RIGHT, -2, 2);
        }
        break;
    }
}

static void nav_changed(lv_event_t *e) {
    (void)e;
    paint_nav(s_nav);
    if (s_suppress || !s_on_nav || !s_nav)
        return;
    s_suppress = true;
    s_on_nav(m3e_nav_selected(s_nav));
    s_suppress = false;
}

static void estop_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_estop(PS_ESTOP_PROMPT));
}

static lv_obj_t *build_estop(lv_obj_t *parent, bool full_width, bool narrow) {
    lv_obj_t *btn = m3e_button_create(parent, LV_SYMBOL_POWER, M3E_BUTTON_ESTOP);
    if (full_width)
        lv_obj_set_width(btn, LV_PCT(100));
    else
        lv_obj_set_size(btn, 96, 44);
    lv_obj_set_height(btn, narrow ? 36 : 44);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(btn, 0, 0, 0);
    lv_obj_set_style_min_width(btn, 0, 0);
    lv_obj_set_style_min_height(btn, 0, 0);
    lv_obj_t *glyph = lv_obj_get_child(btn, 0);
    if (glyph)
        ps_ui_text_font(glyph, &lv_font_montserrat_14);
    lv_obj_t *label = m3e_label_create(btn, "E-STOP", M3E_TEXT_LABEL, M3E_ROLE_ON_ERROR);
    ps_ui_text_font(label, &lv_font_montserrat_10);
    lv_obj_remove_style(btn, m3e_shape_style(M3E_SHAPE_FULL), 0);
    m3e_style_apply_outline(btn, M3E_ROLE_ERROR);
    m3e_style_apply_shape(btn, M3E_SHAPE_MD);
    lv_obj_add_event_cb(btn, estop_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_set_ext_click_area(btn, 4);
    return btn;
}

void ps_shell_build(lv_obj_t *parent, const ps_ui_model *model, ps_breakpoint bp,
                    ps_shell_nav_cb on_nav) {
    (void)bp;
    s_on_nav = on_nav;
    lv_display_t *disp = lv_display_get_default();
    int32_t disp_w = lv_display_get_horizontal_resolution(disp);
    int32_t disp_h = lv_display_get_vertical_resolution(disp);
    bool bottom = disp_h > disp_w;
    bool narrow = disp_w <= 480 && disp_h <= 320;
    int32_t min_dim = disp_w < disp_h ? disp_w : disp_h;
    s_labels = min_dim > 360;
    s_tiny = min_dim <= 360;
    s_badge = model && model->alert_count > 0;

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(root, false);
    lv_obj_set_flex_flow(root, bottom ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    ps_ui_transparent(root);
    ps_ui_pad(root, 0, 0, 0);

    int32_t edge = narrow ? 6 : 10;
    if (!bottom) {
        lv_obj_t *side = ps_ui_col(root);
        lv_obj_set_size(side, narrow ? 44 : 74, LV_PCT(100));
        lv_obj_set_flex_grow(side, 0);
        lv_obj_set_flex_align(side, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_bg_color(side, m3e_color(M3E_ROLE_SURFACE_LOW), 0);
        lv_obj_set_style_bg_opa(side, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(side, 1, 0);
        lv_obj_set_style_border_side(side, LV_BORDER_SIDE_RIGHT, 0);
        lv_obj_set_style_border_color(side, m3e_color(M3E_ROLE_OUTLINE_VARIANT), 0);
        lv_obj_set_style_radius(side, 0, 0);
        ps_ui_pad(side, 3, 2, 0);

        s_nav = m3e_nav_create(side, k_items, PS_SCREEN_COUNT);
        m3e_nav_set_adaptive(s_nav, false);
        m3e_nav_set_layout(s_nav, M3E_NAV_RAIL);
        m3e_nav_set_compact(s_nav, s_labels);
        lv_obj_set_width(s_nav, LV_PCT(100));
        lv_obj_set_flex_grow(s_nav, 1);
        ps_ui_pad(s_nav, 0, 2, 0);
        m3e_nav_set_change_cb(s_nav, nav_changed);
        paint_nav(s_nav);
        s_estop = build_estop(side, true, s_tiny);
    }

    s_content = ps_ui_col(root);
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

    s_banner = ps_ui_label(s_content, "", M3E_TEXT_LABEL, M3E_ROLE_ON_ERROR_CONTAINER);
    lv_obj_set_hidden(s_banner, true);
    lv_obj_set_width(s_banner, LV_PCT(100));
    lv_obj_set_style_bg_opa(s_banner, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_banner, m3e_color(M3E_ROLE_ERROR_CONTAINER), 0);
    lv_obj_set_style_pad_all(s_banner, m3e_space(2), 0);
    lv_obj_set_style_radius(s_banner, m3e_shape_radius(M3E_SHAPE_SM), 0);

    if (bottom) {
        lv_obj_t *bottom_row = ps_ui_row(root);
        lv_obj_set_width(bottom_row, LV_PCT(100));
        lv_obj_set_height(bottom_row, 60);
        lv_obj_set_flex_align(bottom_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        s_nav = m3e_nav_create(bottom_row, k_items, PS_SCREEN_COUNT);
        m3e_nav_set_adaptive(s_nav, false);
        m3e_nav_set_layout(s_nav, M3E_NAV_BAR);
        lv_obj_set_flex_grow(s_nav, 1);
        m3e_nav_set_change_cb(s_nav, nav_changed);
        s_estop = build_estop(bottom_row, false, false);
    }
}

lv_obj_t *ps_shell_content(void) {
    return s_content;
}

void ps_shell_set_selected(int32_t index) {
    if (!s_nav || m3e_nav_selected(s_nav) == index)
        return;
    s_suppress = true;
    m3e_nav_set_selected(s_nav, index);
    s_suppress = false;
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
