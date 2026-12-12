/*
 * Purpose: Composes System as a 4x2 settings tile grid with a Power action.
 * Ownership: Creates widgets under the shell content parent.
 * Threading: Single UI thread; theme toggles rebuild the shell.
 * Lifetime: Widgets are LVGL-owned; no retained state.
 * Related: ui/ps_ui.h, ui/screens/ps_modals.c, libs/m3e
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

typedef struct sys_tile {
    lv_obj_t *card;
    lv_obj_t *caption;
    lv_obj_t *value;
    lv_obj_t *sub;
} sys_tile;

static sys_tile add_tile(lv_obj_t *grid, const char *caption, const char *value, const char *sub,
                         int32_t width_pct, int32_t height_pct) {
    sys_tile t = {0};
    ps_card_parts card = ps_ui_card(grid, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(width_pct), LV_PCT(height_pct));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_space(2), m3e_space(1), m3e_space(1));
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    t.card = card.card;
    t.caption = ps_ui_caption(card.body, caption, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(t.caption);
    t.value = ps_ui_label(card.body, value, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    ps_ui_single_line(t.value);
    t.sub = ps_ui_label(card.body, sub, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(t.sub);
    return t;
}

static void theme_async(void *unused) {
    (void)unused;
    ps_ui_theme_toggle();
}

static void theme_pressed(lv_event_t *e) {
    (void)e;
    lv_async_call(theme_async, NULL);
}

static void rotation_pressed(lv_event_t *e) {
    (void)e;
    ps_toast(ps_ui_layer(), "Rotation is applied by the HAL in M3");
}

static void power_pressed(lv_event_t *e) {
    ps_modal_power(ps_ui_layer(), lv_event_get_user_data(e));
}

static void info_pressed(lv_event_t *e) {
    (void)e;
    ps_toast(ps_ui_layer(), "Update and backup tools arrive after M4");
}

lv_obj_t *ps_screen_system(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(2), 0);

    lv_obj_t *toolbar = ps_ui_row(root);
    lv_obj_set_width(toolbar, LV_PCT(100));
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_label(toolbar, "System Settings", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_obj_t *power = m3e_button_create(toolbar, "Power", M3E_BUTTON_DANGER);
    lv_obj_set_size(power, 96, 44);
    lv_obj_add_event_cb(power, power_pressed, LV_EVENT_CLICKED, (void *)ctx);

    lv_obj_t *grid = lv_obj_create(root);
    lv_obj_set_scrollable(grid, false);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, m3e_space(2), m3e_space(2));

    bool wide = !(ctx->bp == PS_BP_PORTRAIT || ctx->bp == PS_BP_TINY);
    int32_t tw = wide ? 23 : 48;
    bool dark = ctx->model->theme == M3E_MODE_DARK;

    sys_tile printers =
        add_tile(grid, "Printers", ctx->model->snap.printer.host, "Moonraker", tw, 46);
    (void)printers;
    sys_tile network = add_tile(grid, "Network", "Wi-Fi - Offline preview", "Simulated", tw, 46);
    (void)network;
    sys_tile theme =
        add_tile(grid, "Display and Theme", dark ? "Dark" : "Light", "M3 palette - Rotate", tw, 46);
    lv_obj_add_event_cb(theme.card, theme_pressed, LV_EVENT_CLICKED, NULL);
    sys_tile safety = add_tile(grid, "Safety and UI", "E-STOP always", "Safety - Recovery", tw, 46);
    (void)safety;

    char colors[32];
    snprintf(colors, sizeof(colors), "%u colors",
             (unsigned)(ctx->model->color_count > PS_UI_COLORS_MAX ? PS_UI_COLORS_MAX
                                                                   : ctx->model->color_count));
    sys_tile mmu = add_tile(grid, "AFC / MMU", colors, "Direct (1:1)", tw, 46);
    (void)mmu;
    sys_tile health = add_tile(grid, "Host Health", "Good - 46 C", "Mock snapshot", tw, 46);
    (void)health;
    sys_tile updates = add_tile(grid, "Updates", "1 available", "Info - Backup", tw, 46);
    lv_obj_add_event_cb(updates.card, info_pressed, LV_EVENT_CLICKED, NULL);
    sys_tile about = add_tile(grid, "About", "PicoScreen M2b", "eco - landscape", tw, 46);
    lv_obj_add_event_cb(about.card, rotation_pressed, LV_EVENT_CLICKED, NULL);
    return root;
}
