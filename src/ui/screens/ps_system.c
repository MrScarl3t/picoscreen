/*
 * Purpose: Composes the System hub: eight settings tiles plus Help and Power actions.
 * Ownership: Creates widgets under the shell content parent.
 * Threading: Single UI thread; the power action opens a modal.
 * Lifetime: Widgets are LVGL-owned; no retained state.
 * Related: ui/screens/ps_system_pages.c, ui/screens/ps_system_display.c, libs/m3e
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_pages.h"

static void section_pressed(lv_event_t *e) {
    ps_system_section section = (ps_system_section)(intptr_t)lv_event_get_user_data(e);
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), section);
}

static void help_pressed(lv_event_t *e) {
    (void)e;
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_ABOUT);
}

static void power_pressed(lv_event_t *e) {
    ps_modal_power(ps_ui_layer(), (const ps_ui_ctx *)lv_event_get_user_data(e));
}

static void add_alert_dot(lv_obj_t *card) {
    lv_obj_t *dot = ps_ui_dot(card, M3E_ROLE_ERROR, 8);
    if (!dot)
        return;
    lv_obj_set_ignore_layout(dot, true);
    lv_obj_align(dot, LV_ALIGN_TOP_RIGHT, -m3e_space(1), m3e_space(1));
}

static void add_tile(lv_obj_t *row, bool compact, const char *symbol, const char *title,
                     const char *value, const char *sub, int32_t section, bool alert) {
    ps_card_parts card = ps_ui_card(row, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, 0);
    lv_obj_set_height(card.card, LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, compact ? 2 : 6, compact ? 1 : 2, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    if (alert)
        add_alert_dot(card.card);

    lv_obj_t *box =
        ps_ui_chip(card.body, symbol, M3E_ROLE_PRIMARY_CONTAINER, M3E_ROLE_ON_PRIMARY_CONTAINER);
    lv_obj_set_size(box, compact ? 24 : 36, compact ? 24 : 36);
    ps_ui_text_center(box);
    ps_ui_pad(box, 0, 0, 0);
    ps_ui_text_font(box, compact ? &lv_font_montserrat_14 : &lv_font_montserrat_20);

    lv_obj_t *name = ps_ui_label(card.body, title, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(name, LV_PCT(100));
    ps_ui_fit(name);
    ps_ui_text_center(name);
    ps_ui_text_font(name, compact ? &lv_font_montserrat_12 : &lv_font_montserrat_14);

    lv_obj_t *v = ps_ui_label(card.body, value, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(v, LV_PCT(100));
    ps_ui_fit(v);
    ps_ui_text_center(v);
    ps_ui_text_font(v, compact ? &lv_font_montserrat_12 : &lv_font_montserrat_16);

    lv_obj_t *sub_label = ps_ui_label(card.body, sub, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(sub_label, LV_PCT(100));
    ps_ui_fit(sub_label);
    ps_ui_text_center(sub_label);
    ps_ui_text_font(sub_label, compact ? &lv_font_montserrat_10 : &lv_font_montserrat_12);

    lv_obj_add_event_cb(card.card, section_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)section);
}

static const char *link_text(const ps_ui_model *m) {
    switch (m->link_state) {
    case PS_LINK_LIVE:
        return "Connected";
    case PS_LINK_CONNECTING:
        return "Connecting";
    case PS_LINK_STALE:
        return "Stale";
    default:
        return "Offline";
    }
}

static lv_obj_t *build_toolbar(lv_obj_t *root) {
    lv_obj_t *toolbar = ps_ui_row(root);
    lv_obj_set_width(toolbar, LV_PCT(100));
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *titles = ps_ui_col(toolbar);
    lv_obj_set_flex_grow(titles, 1);
    ps_ui_label(titles, "System", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    ps_ui_label(titles, "Device, display and safety", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    return toolbar;
}

static lv_obj_t *build_actions(lv_obj_t *root, const ps_ui_ctx *ctx) {
    lv_obj_t *footer = ps_ui_row(root);
    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *help = m3e_button_create(footer, LV_SYMBOL_LIST "  Help & About", M3E_BUTTON_TONAL);
    lv_obj_set_height(help, 38);
    ps_ui_dense(help);
    lv_obj_set_ext_click_area(help, 5);
    lv_obj_add_event_cb(help, help_pressed, LV_EVENT_CLICKED, NULL);

    lv_obj_t *power = m3e_button_create(footer, LV_SYMBOL_POWER "  Power", M3E_BUTTON_DANGER);
    lv_obj_set_size(power, 120, 38);
    ps_ui_dense(power);
    lv_obj_set_ext_click_area(power, 5);
    lv_obj_add_event_cb(power, power_pressed, LV_EVENT_CLICKED, (void *)ctx);
    return footer;
}

lv_obj_t *ps_screen_system(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(2), 0);

    build_toolbar(root);

    bool compact = ps_breakpoint_compact(ctx->bp);
    int32_t disp_w = lv_display_get_horizontal_resolution(NULL);
    int32_t disp_h = lv_display_get_vertical_resolution(NULL);
    bool portrait = disp_h > disp_w && disp_w < 640;
    int row_count = portrait ? 4 : 2;

    lv_obj_t *grid = ps_ui_col(root);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    ps_ui_pad(grid, 0, m3e_space(2), 0);
    lv_obj_t *rows[4];
    for (int r = 0; r < row_count; r++) {
        rows[r] = ps_ui_row(grid);
        lv_obj_set_width(rows[r], LV_PCT(100));
        lv_obj_set_height(rows[r], 0);
        lv_obj_set_flex_grow(rows[r], 1);
        ps_ui_min_height(rows[r], 84);
        ps_ui_pad(rows[r], 0, 0, m3e_space(2));
        lv_obj_set_flex_align(rows[r], LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
    }

    char host_port[96];
    snprintf(host_port, sizeof(host_port), "%s:%u", m->snap.printer.host,
             (unsigned)m->snap.printer.port);
    char rotation[24];
    snprintf(rotation, sizeof(rotation), "Rotate %d deg", (int)m->rotation);

    bool mmu = (m->caps.flags & PS_CAP_MMU) != 0;
    char lanes[32];
#if PS_TIER_ID >= 3
    if (m->spools.lane_count > 0)
        snprintf(lanes, sizeof(lanes), "%u lane%s", (unsigned)m->spools.lane_count,
                 m->spools.lane_count == 1 ? "" : "s");
    else
        snprintf(lanes, sizeof(lanes), "No changer detected");
#else
    snprintf(lanes, sizeof(lanes), "Direct 1:1");
#endif
    char health[32];
    if (m->mcu_temp_valid)
        snprintf(health, sizeof(health), "MCU %.0f C", (double)m->mcu_temp_c);
    else if (m->host_temp_valid)
        snprintf(health, sizeof(health), "Host %.0f C", (double)m->host_temp_c);
    else
        snprintf(health, sizeof(health), "No sensors");
    char updates[32];
#if PS_TIER_ID >= 4
    uint8_t pending = ps_updates_pending(&m->updates);
    if (pending > 0)
        snprintf(updates, sizeof(updates), "%u available", (unsigned)pending);
    else
        snprintf(updates, sizeof(updates), "Up to date");
#else
    snprintf(updates, sizeof(updates), "Pro tier only");
#endif

    const char *printer_value = m->snap.printer.name[0] ? m->snap.printer.name : "Moonraker";
    const char *printer_sub = m->snap.printer.host[0] ? host_port : "Not configured";
    const char *safety_value = m->control_enabled ? "Prompt" : "Locked";
    const char *safety_sub = m->control_enabled ? "E-stop always visible" : "Commands blocked";

    if (portrait) {
        add_tile(rows[0], compact, LV_SYMBOL_LIST, "Printers", printer_value, printer_sub,
                 PS_SYS_PRINTERS, false);
        add_tile(rows[0], compact, LV_SYMBOL_WIFI, "Network", link_text(m), "Interface: config",
                 PS_SYS_NETWORK, false);
        add_tile(rows[1], compact, LV_SYMBOL_IMAGE, "Display & Theme",
                 m->theme == M3E_MODE_DARK ? "Dark" : "Light", rotation, PS_SYS_DISPLAY, false);
        add_tile(rows[1], compact, LV_SYMBOL_WARNING, "Safety & UI", safety_value, safety_sub,
                 PS_SYS_SAFETY, !m->control_enabled);
        add_tile(rows[2], compact, LV_SYMBOL_DRIVE, "AFC / MMU", mmu ? "MMU" : "Direct", lanes,
                 PS_SYS_MMU, false);
        add_tile(rows[2], compact, LV_SYMBOL_LOOP, "Host Health", link_text(m), health,
                 PS_SYS_HEALTH, false);
        add_tile(rows[3], compact, LV_SYMBOL_DOWNLOAD, "Updates", updates,
                 PS_TIER_ID >= 4 ? "Update manager" : PS_TIER_NAME, PS_SYS_UPDATES, false);
        add_tile(rows[3], compact, LV_SYMBOL_SETTINGS, "About", PS_VERSION,
                 ps_firmware_name(m->firmware), PS_SYS_ABOUT, false);
    } else {
        add_tile(rows[0], compact, LV_SYMBOL_LIST, "Printers", printer_value, printer_sub,
                 PS_SYS_PRINTERS, false);
        add_tile(rows[0], compact, LV_SYMBOL_WIFI, "Network", link_text(m), "Interface: config",
                 PS_SYS_NETWORK, false);
        add_tile(rows[0], compact, LV_SYMBOL_IMAGE, "Display & Theme",
                 m->theme == M3E_MODE_DARK ? "Dark" : "Light", rotation, PS_SYS_DISPLAY, false);
        add_tile(rows[0], compact, LV_SYMBOL_WARNING, "Safety & UI", safety_value, safety_sub,
                 PS_SYS_SAFETY, !m->control_enabled);
        add_tile(rows[1], compact, LV_SYMBOL_DRIVE, "AFC / MMU", mmu ? "MMU" : "Direct", lanes,
                 PS_SYS_MMU, false);
        add_tile(rows[1], compact, LV_SYMBOL_LOOP, "Host Health", link_text(m), health,
                 PS_SYS_HEALTH, false);
        add_tile(rows[1], compact, LV_SYMBOL_DOWNLOAD, "Updates", updates,
                 PS_TIER_ID >= 4 ? "Update manager" : PS_TIER_NAME, PS_SYS_UPDATES, false);
        add_tile(rows[1], compact, LV_SYMBOL_SETTINGS, "About", PS_VERSION,
                 ps_firmware_name(m->firmware), PS_SYS_ABOUT, false);
    }

    build_actions(root, ctx);
    return root;
}
