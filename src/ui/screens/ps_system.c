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
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

typedef struct sys_tile {
    lv_obj_t *card;
    lv_obj_t *caption;
    lv_obj_t *value;
    lv_obj_t *sub;
} sys_tile;

static bool s_dense;

static sys_tile add_tile(lv_obj_t *grid, const char *caption, const char *value, const char *sub,
                         int32_t width_pct, int32_t height_px) {
    sys_tile t = {0};
    ps_card_parts card = ps_ui_card(grid, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(width_pct), height_px);
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, s_dense ? m3e_space(1) : m3e_space(2), m3e_space(1), m3e_space(1));
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    t.card = card.card;
    t.caption = ps_ui_caption(card.body, caption, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(t.caption);
    t.value = ps_ui_label(card.body, value, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    ps_ui_fit(t.value);
    t.sub = ps_ui_label(card.body, sub, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(t.sub);
    if (s_dense)
        lv_obj_set_hidden(t.sub, true);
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

#if PS_TIER_ID >= 4
static void update_pressed(lv_event_t *e) {
    const char *name = (const char *)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_update_component(name));
}

static void power_toggle_pressed(lv_event_t *e) {
    const ps_power_device *device = (const ps_power_device *)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_power_toggle(device->device, !device->on, false));
}

static void tier_panels(lv_obj_t *root, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    ps_card_parts card = ps_ui_card(root, "Updates and Power", M3E_CARD_ELEVATED);
    lv_obj_set_width(card.card, LV_PCT(100));
    char summary[96];
    snprintf(summary, sizeof(summary), "%u updates pending - %u power devices",
             (unsigned)ps_updates_pending(&model->updates), (unsigned)model->power.count);
    ps_ui_caption(card.body, summary, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    uint8_t shown = 0;
    for (uint8_t i = 0; i < model->updates.count && shown < 4; i++) {
        const ps_update_component *component = &model->updates.components[i];
        if (component->state == PS_UPDATE_UP_TO_DATE) {
            continue;
        }
        char label[72];
        snprintf(label, sizeof(label), "%s: %s", component->name,
                 ps_update_state_name(component->state));
        lv_obj_t *button = m3e_button_create(row, label, M3E_BUTTON_TONAL);
        lv_obj_set_height(button, 48);
        lv_obj_add_event_cb(button, update_pressed, LV_EVENT_CLICKED, (void *)component->name);
        shown++;
    }
    for (uint8_t i = 0; i < model->power.count && i < 4; i++) {
        const ps_power_device *device = &model->power.devices[i];
        char label[72];
        snprintf(label, sizeof(label), "%s %s", device->device, device->on ? "On" : "Off");
        lv_obj_t *button =
            m3e_button_create(row, label, device->on ? M3E_BUTTON_TONAL : M3E_BUTTON_OUTLINED);
        lv_obj_set_height(button, 48);
        lv_obj_add_event_cb(button, power_toggle_pressed, LV_EVENT_CLICKED, (void *)device);
    }
}

#if PS_TIER_ID >= 5
static void diag_panel(lv_obj_t *root, const ps_ui_ctx *ctx) {
    const ps_diag *diag = &ctx->model->diag;
    ps_card_parts card = ps_ui_card(root, "Diagnostics", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    char text[160];
    snprintf(text, sizeof(text),
             "RSS %u KiB  PSS %u KiB\nWS %u ms  reconnects %u\nFPS %u.%u  flush %u",
             (unsigned)diag->rss_kib, (unsigned)diag->pss_kib, (unsigned)diag->ws_rtt_ms,
             (unsigned)diag->ws_reconnects, (unsigned)(diag->fps_x10 / 10u),
             (unsigned)(diag->fps_x10 % 10u), (unsigned)diag->flush_count);
    lv_obj_t *label = ps_ui_label(card.body, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
}
#endif
#endif

lv_obj_t *ps_screen_system(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(root, true);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_OFF);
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
    lv_obj_set_flex_grow(grid, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, m3e_space(2), m3e_space(2));

    bool wide = !(ctx->bp == PS_BP_PORTRAIT || ctx->bp == PS_BP_TINY);
    bool dense = ps_breakpoint_compact(ctx->bp);
    int32_t tw = dense ? 31 : 23;
    int32_t th = dense ? 60 : 88;
    s_dense = dense;
    lv_obj_set_height(grid, dense ? 200 : (wide ? 192 : 376));
    bool dark = ctx->model->theme == M3E_MODE_DARK;
    const ps_ui_model *m = ctx->model;

    sys_tile printers = add_tile(grid, "Printers", m->snap.printer.host, "Moonraker API", tw, th);
    (void)printers;

    const char *link = "Offline";
    if (m->link_state == PS_LINK_LIVE)
        link = "Connected";
    else if (m->link_state == PS_LINK_CONNECTING)
        link = "Connecting";
    else if (m->link_state == PS_LINK_STALE)
        link = "Stale";
    sys_tile network = add_tile(grid, "Network", link,
                                m->link_stale ? "Data may be stale" : "Live telemetry", tw, th);
    (void)network;

    sys_tile theme =
        add_tile(grid, "Display and Theme", dark ? "Dark" : "Light", "M3 Expressive", tw, th);
    lv_obj_add_event_cb(theme.card, theme_pressed, LV_EVENT_CLICKED, NULL);

    sys_tile safety =
        add_tile(grid, "Safety and UI", "E-STOP", "Always visible - hold to confirm", tw, th);
    (void)safety;

    char colors[32];
    snprintf(colors, sizeof(colors), "%u loaded",
             (unsigned)(m->color_count > PS_UI_COLORS_MAX ? PS_UI_COLORS_MAX : m->color_count));
    sys_tile mmu =
        add_tile(grid, "AFC / MMU", (m->caps.flags & PS_CAP_MMU) ? "MMU detected" : "Direct (1:1)",
                 colors, tw, th);
    (void)mmu;

    char objects[32];
    snprintf(objects, sizeof(objects), "%u objects", (unsigned)m->caps.object_count);
    sys_tile health = add_tile(grid, "Firmware", ps_firmware_name(m->firmware), objects, tw, th);
    (void)health;

#if PS_TIER_ID >= 4
    char pending[32];
    snprintf(pending, sizeof(pending), "%u pending", (unsigned)ps_updates_pending(&m->updates));
    sys_tile updates = add_tile(grid, "Updates", pending, PS_TIER_NAME, tw, th);
#else
    sys_tile updates = add_tile(grid, "Updates", "Unavailable", PS_TIER_NAME, tw, th);
#endif
    lv_obj_add_event_cb(updates.card, info_pressed, LV_EVENT_CLICKED, NULL);

    sys_tile about = add_tile(grid, "About", "PicoScreen", PS_TIER_NAME, tw, th);
    lv_obj_add_event_cb(about.card, rotation_pressed, LV_EVENT_CLICKED, NULL);
#if PS_TIER_ID >= 4
    tier_panels(root, ctx);
#endif
#if PS_TIER_ID >= 5
    diag_panel(root, ctx);
#endif
    return root;
}
