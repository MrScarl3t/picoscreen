/*
 * Purpose: Interactive System hub subpages (printers, safety, MMU, health, updates, about).
 * Ownership: Creates one self-contained subpage under the caller's parent.
 * Threading: Single UI thread only.
 * Lifetime: Subpage widgets self-delete with their parent layer.
 * Related: ui/screens/ps_system.c, ui/screens/ps_system_display.c
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

typedef struct sys_page {
    lv_obj_t *dialog;
    lv_obj_t *body;
} sys_page;

static void back_pressed(lv_event_t *e) {
    m3e_modal_close((lv_obj_t *)lv_event_get_user_data(e));
}

static int32_t page_body_height(void) {
    int32_t h = lv_display_get_vertical_resolution(NULL);
    int32_t body = h - 150;
    if (body < 120)
        body = 120;
    if (body > 360)
        body = 360;
    return body;
}

static sys_page open_page(lv_obj_t *parent, const char *title) {
    sys_page page = {0};
    page.dialog = m3e_modal_create(parent, title);
    page.body = m3e_modal_body(page.dialog);
    lv_obj_set_height(page.body, page_body_height());
    lv_obj_set_scrollable(page.body, true);
    lv_obj_set_scroll_dir(page.body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(page.body, LV_SCROLLBAR_MODE_OFF);
    lv_obj_t *footer = m3e_modal_footer(page.dialog);
    lv_obj_t *back = m3e_button_create(footer, LV_SYMBOL_LEFT "  Back", M3E_BUTTON_TONAL);
    lv_obj_set_height(back, 40);
    ps_ui_dense(back);
    lv_obj_set_ext_click_area(back, 4);
    lv_obj_add_event_cb(back, back_pressed, LV_EVENT_CLICKED, page.dialog);
    return page;
}

static void info_row(lv_obj_t *body, const char *label, const char *value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *left = ps_ui_label(row, label, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(left);
    lv_obj_t *right = ps_ui_label(row, value, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(right, LV_PCT(58));
    lv_label_set_long_mode(right, LV_LABEL_LONG_DOT);
}

static lv_obj_t *action(lv_obj_t *body, const char *label, lv_event_cb_t cb, void *data,
                        m3e_button_variant_t variant) {
    lv_obj_t *button = m3e_button_create(body, label, variant);
    lv_obj_set_width(button, LV_PCT(100));
    lv_obj_set_height(button, 40);
    ps_ui_dense(button);
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

static void intent_pressed(lv_event_t *e) {
    ps_command_intent intent = ps_intent_make((ps_intent_kind)(intptr_t)lv_event_get_user_data(e));
    (void)ps_ui_intent_submit(intent);
}

static const char *link_name(const ps_ui_model *m) {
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

static void printers_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    sys_page page = open_page(parent, "Printers");
    const ps_ui_model *m = ctx->model;
    char text[64];
    info_row(page.body, "Host", m->snap.printer.host[0] ? m->snap.printer.host : "Not set");
    snprintf(text, sizeof(text), "%u", (unsigned)m->snap.printer.port);
    info_row(page.body, "Port", text);
    info_row(page.body, "Name", m->snap.printer.name[0] ? m->snap.printer.name : "Moonraker");
    info_row(page.body, "Link", link_name(m));
    info_row(page.body, "Firmware", ps_firmware_name(m->firmware));
#if PS_TIER_ID >= 5
    snprintf(text, sizeof(text), "%u", (unsigned)m->diag.ws_reconnects);
    info_row(page.body, "Reconnects", text);
    snprintf(text, sizeof(text), "%u ms", (unsigned)m->diag.ws_rtt_ms);
    info_row(page.body, "WS latency", text);
#else
    info_row(page.body, "Reconnect info", "Pro tier only");
#endif
    action(page.body, "Restart firmware", intent_pressed,
           (void *)(intptr_t)PS_INTENT_FIRMWARE_RESTART, M3E_BUTTON_OUTLINED);
}

static void safety_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    sys_page page = open_page(parent, "Safety & UI");
    const ps_ui_model *m = ctx->model;
    info_row(page.body, "E-stop mode", "Prompt");
    info_row(page.body, "E-stop target", "Motion + heaters");
    info_row(page.body, "UI commands", m->control_enabled ? "Unlocked" : "Locked");
    info_row(page.body, "Touch lock", "Hold to lock");
    info_row(page.body, "Log level", "Config only");
    action(page.body, "Lock screen now", intent_pressed, (void *)(intptr_t)PS_INTENT_SCREEN_LOCK,
           M3E_BUTTON_TONAL);
    ps_ui_caption(page.body, "E-stop mode, hold time and log level load from picoscreen.cfg.",
                  M3E_ROLE_ON_SURFACE_VARIANT);
}

static void mmu_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    sys_page page = open_page(parent, "AFC / MMU");
    const ps_ui_model *m = ctx->model;
    bool mmu = (m->caps.flags & PS_CAP_MMU) != 0;
    info_row(page.body, "Mode", mmu ? "MMU changer" : "Direct 1:1");
#if PS_TIER_ID >= 3
    char text[64];
    snprintf(text, sizeof(text), "%u", (unsigned)m->spools.lane_count);
    info_row(page.body, "Lanes", text);
    for (uint8_t i = 0; i < m->spools.lane_count && i < 6u; i++) {
        const ps_tool_lane *lane = &m->spools.lanes[i];
        char value[64];
        if (lane->remaining_pct >= 0.0f)
            snprintf(value, sizeof(value), "%s  %.0f%%", lane->material,
                     (double)lane->remaining_pct);
        else
            snprintf(value, sizeof(value), "%s  --", lane->material);
        char label[8];
        snprintf(label, sizeof(label), "T%u", (unsigned)lane->index);
        info_row(page.body, label, value);
    }
    if (m->spools.active_id != 0)
        action(page.body, "Unload active spool", intent_pressed,
               (void *)(intptr_t)PS_INTENT_SPOOL_UNLOAD, M3E_BUTTON_OUTLINED);
    else
        info_row(page.body, "Active spool", "None");
#else
    info_row(page.body, "Lanes", "Not in this tier");
    info_row(page.body, "Active spool", "None");
#endif
    ps_ui_caption(page.body, "Wipe and lane LEDs have no command adapter in this build.",
                  M3E_ROLE_ON_SURFACE_VARIANT);
}

static void health_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    sys_page page = open_page(parent, "Host Health");
    const ps_ui_model *m = ctx->model;
    char text[64];
    bool good = m->link_state == PS_LINK_LIVE && (m->mcu_temp_valid || m->host_temp_valid);
    info_row(page.body, "Status", good ? "Good" : "No data");
    info_row(page.body, "Link", link_name(m));
    if (m->mcu_temp_valid)
        snprintf(text, sizeof(text), "%.0f C", (double)m->mcu_temp_c);
    else
        snprintf(text, sizeof(text), "No data");
    info_row(page.body, "MCU temp", text);
    if (m->host_temp_valid)
        snprintf(text, sizeof(text), "%.0f C", (double)m->host_temp_c);
    else
        snprintf(text, sizeof(text), "No data");
    info_row(page.body, "Host temp", text);
    snprintf(text, sizeof(text), "%u", (unsigned)m->caps.object_count);
    info_row(page.body, "Objects", text);
#if PS_TIER_ID >= 5
    snprintf(text, sizeof(text), "%u KiB", (unsigned)m->diag.rss_kib);
    info_row(page.body, "RSS", text);
    snprintf(text, sizeof(text), "%u s", (unsigned)m->diag.uptime_s);
    info_row(page.body, "Uptime", text);
    snprintf(text, sizeof(text), "%u.%u", (unsigned)(m->diag.fps_x10 / 10u),
             (unsigned)(m->diag.fps_x10 % 10u));
    info_row(page.body, "FPS", text);
    snprintf(text, sizeof(text), "%u ms", (unsigned)m->diag.ws_rtt_ms);
    info_row(page.body, "WS RTT", text);
#else
    info_row(page.body, "Diagnostics", "Pro tier only");
#endif
}

#if PS_TIER_ID >= 4
static void update_pressed(lv_event_t *e) {
    const char *name = (const char *)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_update_component(name));
}
#endif

static void updates_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    sys_page page = open_page(parent, "Updates");
#if PS_TIER_ID >= 4
    const ps_update_status *updates = &ctx->model->updates;
    if (!updates->enabled || !updates->available) {
        info_row(page.body, "Status", "Unavailable");
        ps_ui_caption(page.body, "Moonraker update manager is not available.",
                      M3E_ROLE_ON_SURFACE_VARIANT);
        return;
    }
    uint8_t pending = ps_updates_pending(updates);
    char status[32];
    if (pending > 0)
        snprintf(status, sizeof(status), "%u available", (unsigned)pending);
    else
        snprintf(status, sizeof(status), "Up to date");
    info_row(page.body, "Packages", status);
    for (uint8_t i = 0; i < updates->count && i < 6; i++) {
        const ps_update_component *component = &updates->components[i];
        char text[64];
        snprintf(text, sizeof(text), "%s  %s", component->current,
                 ps_update_state_name(component->state));
        info_row(page.body, component->name, text);
        if (component->state != PS_UPDATE_UP_TO_DATE) {
            char label[64];
            snprintf(label, sizeof(label), "Update %s", component->name);
            action(page.body, label, update_pressed, (void *)component->name, M3E_BUTTON_TONAL);
        }
    }
#else
    (void)ctx;
    info_row(page.body, "Status", "Unavailable in this tier");
    ps_ui_caption(page.body, "Update manager requires the pro or full build.",
                  M3E_ROLE_ON_SURFACE_VARIANT);
#endif
}

static void about_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    sys_page page = open_page(parent, "About");
    char text[96];
    info_row(page.body, "PicoScreen", PS_VERSION);
    info_row(page.body, "Build tier", PS_TIER_NAME);
    info_row(page.body, "Firmware", ps_firmware_name(ctx->model->firmware));
    snprintf(text, sizeof(text), "%s:%u", ctx->model->snap.printer.host,
             (unsigned)ctx->model->snap.printer.port);
    info_row(page.body, "Moonraker", text);
    info_row(page.body, "UI", "LVGL 9.6 / m3e");
    ps_ui_caption(page.body, "Backup: copy picoscreen.cfg and the binary before upgrading.",
                  M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_caption(page.body, "Maintenance notes live in docs/ARCHITECTURE.md.",
                  M3E_ROLE_ON_SURFACE_VARIANT);
}

void ps_system_open_section(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_system_section section) {
    if (!parent || !ctx)
        return;
    switch (section) {
    case PS_SYS_PRINTERS:
        printers_page(parent, ctx);
        break;
    case PS_SYS_NETWORK:
        ps_system_open_network_page(parent, ctx);
        break;
    case PS_SYS_DISPLAY:
        ps_system_open_display_page(parent, ctx);
        break;
    case PS_SYS_SAFETY:
        safety_page(parent, ctx);
        break;
    case PS_SYS_MMU:
        mmu_page(parent, ctx);
        break;
    case PS_SYS_HEALTH:
        health_page(parent, ctx);
        break;
    case PS_SYS_UPDATES:
        updates_page(parent, ctx);
        break;
    case PS_SYS_ABOUT:
    default:
        about_page(parent, ctx);
        break;
    }
}
