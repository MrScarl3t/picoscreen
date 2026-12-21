/*
 * Purpose: Composes Console with Terminal, Tune and Calibrate panes plus macro chips.
 * Ownership: Creates widgets under the shell content parent; pane pointers are static.
 * Threading: Single UI thread; intents are queued, never sent from here.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation.
 * Related: ui/screens/ps_console_tune.c, ps_console_calibrate.c, ps_console_keyboard.c,
 * ps_text_keyboard.c
 */
#include <stdio.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_console_calibrate.h"
#include "ui/screens/ps_console_keyboard.h"
#include "ui/screens/ps_console_macros.h"
#include "ui/screens/ps_console_terminal.h"

static lv_obj_t *s_root;
static lv_obj_t *s_pane;
static lv_obj_t *s_terminal_tools;
static int32_t s_pane_tab = -1;

static void console_mount(lv_obj_t *root, int32_t tab);

static int32_t console_tab(void) {
    int32_t tab = ps_ui_screen_subtab(PS_SCREEN_ID_console);
    if (tab < 0)
        tab = 0;
    if (tab > 3)
        tab = 3;
    if (tab == 2 && !ps_policy_allow_calibration())
        tab = 0;
    return tab;
}

void ps_console_show_tab(int32_t index) {
    index = index < 0 ? 0 : (index > 3 ? 3 : index);
    if (index == 2 && !ps_policy_allow_calibration())
        index = 0;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_console, index);
}

static void console_deleted(lv_event_t *e) {
    (void)e;
    s_root = s_terminal_tools = NULL;
    s_pane = NULL;
    s_pane_tab = -1;
    ps_console_terminal_reset();
    ps_console_autocomplete_reset();
}

static void exclusive_chip(lv_event_t *e) {
    lv_obj_t *chip = lv_event_get_current_target(e);
    lv_obj_t *bar = lv_obj_get_parent(chip);
    if (!bar)
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
        lv_obj_t *child = lv_obj_get_child(bar, (int32_t)i);
        lv_obj_t *label = lv_obj_get_child(child, 0);
        if (child == chip) {
            lv_obj_add_state(child, LV_STATE_CHECKED);
            if (label)
                lv_obj_add_state(label, LV_STATE_CHECKED);
        } else {
            lv_obj_remove_state(child, LV_STATE_CHECKED);
            if (label)
                lv_obj_remove_state(label, LV_STATE_CHECKED);
        }
    }
}

static void tab_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (!ps_policy_allow_terminal() || (index == 2 && !ps_policy_allow_calibration()))
        return;
    if (ps_ui_subtab_pressed(PS_SCREEN_ID_console, index))
        return;
    exclusive_chip(e);
    ps_console_show_tab(index);
    if (s_root && index != s_pane_tab)
        console_mount(s_root, index);
}

static lv_obj_t *(*const k_console_panes[4])(lv_obj_t *, const ps_ui_ctx *) = {
    ps_console_terminal_pane, ps_console_tune_pane, ps_console_calibrate_pane,
    ps_console_macros_pane};
static void console_mount(lv_obj_t *root, int32_t tab) {
    if (tab == 2 && !ps_policy_allow_calibration())
        tab = 0;
    if (s_pane)
        lv_obj_delete(s_pane);
    ps_console_terminal_reset();
    ps_console_autocomplete_reset();
    s_pane = k_console_panes[tab](root, ps_ui_ctx_get());
    if (s_pane)
        lv_obj_set_flex_grow(s_pane, 1);
    s_pane_tab = tab;
    if (s_terminal_tools) {
        lv_obj_clean(s_terminal_tools);
        lv_obj_set_hidden(s_terminal_tools, tab != 0);
        if (tab == 0)
            ps_console_terminal_tools(s_terminal_tools);
    }
}

static void tiny(lv_obj_t *obj) {
    ps_ui_text_font(obj, &lv_font_montserrat_10);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        ps_ui_text_font(lv_obj_get_child(obj, (int32_t)i), &lv_font_montserrat_10);
}

/* High dot is U+2022: the bundled Montserrat subsets have no U+00B7 glyph. */
static void badge_text(const ps_ui_model *model, char *out, size_t cap) {
    const char *fw = ps_firmware_name(model->firmware);
    if (model->firmware == PS_FIRMWARE_UNKNOWN)
        fw = "Klipper";
    if (model->kinematics[0])
        snprintf(out, cap, "%s \xE2\x80\xA2 %s", fw, model->kinematics);
    else
        snprintf(out, cap, "%s", fw);
}

lv_obj_t *ps_screen_console(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root;
    char badge[48];
    lv_obj_t *seg;
    lv_obj_t *right;
    if (!ps_policy_allow_terminal()) {
        root = ps_ui_col(parent);
        lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
        ps_ui_caption(root, "Terminal access is disabled by OEM policy.",
                      M3E_ROLE_ON_SURFACE_VARIANT);
        return root;
    }
    (void)ps_console_macros_load(ctx);
    root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);

    lv_obj_t *top = ps_ui_row(root);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_height(top, m3e_scale_px(32));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    const char *tabs[] = {"Terminal", "Tune", "Calibrate", "Macros"};
    int32_t tab = console_tab();
    seg = ps_ui_segment(top, tabs, 4, (uint32_t)tab, tab_selected);
    lv_obj_set_width(seg, LV_SIZE_CONTENT);
    lv_obj_set_height(seg, m3e_scale_px(32));
    lv_obj_set_flex_flow(seg, LV_FLEX_FLOW_ROW);
    for (uint32_t i = 0; i < lv_obj_get_child_count(seg); i++)
        tiny(lv_obj_get_child(seg, (int32_t)i));
    if (!ps_policy_allow_calibration() && lv_obj_get_child_count(seg) > 2)
        lv_obj_set_hidden(lv_obj_get_child(seg, 2), true);

    right = ps_ui_row(top);
    lv_obj_set_width(right, LV_SIZE_CONTENT);
    ps_ui_pad(right, 0, 0, m3e_space(1));
    badge_text(ctx->model, badge, sizeof(badge));
    lv_obj_t *pill =
        ps_ui_chip(right, badge, M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_ROLE_ON_SURFACE_VARIANT);
    m3e_style_apply_outline(pill, M3E_ROLE_OUTLINE_VARIANT);
    ps_ui_text_font(pill, &lv_font_montserrat_10);

    s_terminal_tools = ps_ui_row(right);
    lv_obj_set_width(s_terminal_tools, LV_SIZE_CONTENT);
    ps_ui_pad(s_terminal_tools, 0, 0, m3e_space(1));

    s_root = root;
    s_pane = NULL;
    s_pane_tab = -1;
    console_mount(root, tab);
    lv_obj_add_event_cb(root, console_deleted, LV_EVENT_DELETE, NULL);
    return root;
}
