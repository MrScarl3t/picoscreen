/*
 * Purpose: Interactive System subpages (printers, safety, MMU, health) plus the page dispatch.
 * Ownership: Appends content to the caller's subpage container; settings notify the app.
 * Threading: Single UI thread only; local UI state is file-static.
 * Lifetime: All widgets are LVGL-owned by the subpage container.
 * Related: ui/screens/ps_system.c, ps_system_display.c, ps_system_pages_info.c
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"

/* Safety preferences; auto-sleep notifies the app for persistence and hardware. */
static int32_t s_estop_mode;
static int32_t s_auto_sleep = -1;
static const int32_t s_sleep_seconds[] = {0, 300, 600, 1800};

static int32_t sleep_index(int32_t seconds) {
    for (int32_t i = 0; i < 4; i++) {
        if (s_sleep_seconds[i] == seconds)
            return i;
    }
    return 2;
}

static void refresh_async(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
}

static void estop_selected(lv_event_t *e) {
    s_estop_mode = (int32_t)(intptr_t)lv_event_get_user_data(e);
    lv_async_call(refresh_async, NULL);
}

static void sleep_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 3)
        index = 2;
    s_auto_sleep = s_sleep_seconds[index];
    ps_ui_notify_setting(PS_UI_SETTING_AUTO_SLEEP, s_auto_sleep);
    lv_async_call(refresh_async, NULL);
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
    const ps_ui_model *m = ctx->model;
    char text[32];
    ps_card_parts card = ps_sys_card(parent);
    ps_sys_info(card.body, "Host", m->snap.printer.host[0] ? m->snap.printer.host : "Not set");
    snprintf(text, sizeof(text), "%u", (unsigned)m->snap.printer.port);
    ps_sys_info(card.body, "Port", text);
    ps_sys_info(card.body, "Name", m->snap.printer.name[0] ? m->snap.printer.name : "Moonraker");
    ps_sys_info(card.body, "Link", link_name(m));
    ps_sys_info(card.body, "Firmware", ps_firmware_name(m->firmware));
    ps_sys_action(card.body, "Restart firmware", intent_pressed,
                  (void *)(intptr_t)PS_INTENT_FIRMWARE_RESTART, M3E_BUTTON_OUTLINED);
    ps_sys_note(card.body, "Host changes load from picoscreen.cfg at boot.");
}

static void safety_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (s_auto_sleep < 0) {
        int32_t index = sleep_index(ctx->model->auto_sleep);
        s_auto_sleep = s_sleep_seconds[index];
    }
    ps_card_parts card = ps_sys_card(parent);
    lv_obj_t *heading =
        ps_ui_label(card.body, "E-Stop mode", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(heading, &lv_font_montserrat_12);
    static const char *const modes[] = {"Hold", "Tap"};
    lv_obj_t *mode = ps_ui_segment(card.body, modes, 2, (uint32_t)s_estop_mode, estop_selected);
    lv_obj_set_width(mode, LV_PCT(100));

    ps_card_parts sleep_card = ps_sys_card(parent);
    lv_obj_t *sleep_heading =
        ps_ui_label(sleep_card.body, "Auto-sleep", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(sleep_heading, &lv_font_montserrat_12);
    static const char *const delays[] = {"Never", "5m", "10m", "30m"};
    uint32_t sleep_active = (uint32_t)sleep_index(s_auto_sleep);
    lv_obj_t *sleep = ps_ui_segment(sleep_card.body, delays, 4, sleep_active, sleep_selected);
    lv_obj_set_width(sleep, LV_PCT(100));
    ps_sys_note(sleep_card.body, "Applies immediately and saves to picoscreen.cfg.");
}

static void mmu_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    bool mmu = (m->caps.flags & PS_CAP_MMU) != 0;
    ps_card_parts card = ps_sys_card(parent);
    ps_sys_info(card.body, "Mode", mmu ? "MMU changer" : "Direct (1:1)");
#if PS_TIER_ID >= 3
    char text[64];
    snprintf(text, sizeof(text), "%u", (unsigned)m->spools.lane_count);
    ps_sys_info(card.body, "Lanes", text);
    for (uint8_t i = 0; i < m->spools.lane_count && i < 6u; i++) {
        const ps_tool_lane *lane = &m->spools.lanes[i];
        char label[8];
        snprintf(label, sizeof(label), "T%u", (unsigned)lane->index);
        if (lane->remaining_pct >= 0.0f)
            snprintf(text, sizeof(text), "%s  %.0f%%", lane->material, (double)lane->remaining_pct);
        else
            snprintf(text, sizeof(text), "%s  --", lane->material);
        ps_sys_info(card.body, label, text);
    }
    if (m->spools.active_id != 0)
        ps_sys_action(card.body, "Unload active spool", intent_pressed,
                      (void *)(intptr_t)PS_INTENT_SPOOL_UNLOAD, M3E_BUTTON_OUTLINED);
    else
        ps_sys_info(card.body, "Active spool", "None");
#else
    ps_sys_info(card.body, "Lanes", "1");
    ps_sys_info(card.body, "Active spool", "None");
#endif
}

static void health_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    char text[32];
    bool good = m->link_state == PS_LINK_LIVE && (m->mcu_temp_valid || m->host_temp_valid);
    ps_card_parts card = ps_sys_card(parent);
    ps_sys_info(card.body, "Status", good ? "Good" : "No data");
    ps_sys_info(card.body, "Link", link_name(m));
    if (m->mcu_temp_valid)
        snprintf(text, sizeof(text), "%.0f°C", (double)m->mcu_temp_c);
    else
        snprintf(text, sizeof(text), "No data");
    ps_sys_info(card.body, "MCU temp", text);
    if (m->host_temp_valid)
        snprintf(text, sizeof(text), "%.0f°C", (double)m->host_temp_c);
    else
        snprintf(text, sizeof(text), "No data");
    ps_sys_info(card.body, "Host temp", text);
    snprintf(text, sizeof(text), "%u", (unsigned)m->caps.object_count);
    ps_sys_info(card.body, "Objects", text);
}

const char *ps_system_section_title(ps_system_section section) {
    switch (section) {
    case PS_SYS_PRINTERS:
        return "Printers";
    case PS_SYS_NETWORK:
        return "Network";
    case PS_SYS_DISPLAY:
        return "Display & Theme";
    case PS_SYS_SAFETY:
        return "Safety & UI";
    case PS_SYS_MMU:
        return "AFC / MMU";
    case PS_SYS_HEALTH:
        return "Host Health";
    case PS_SYS_UPDATES:
        return "Updates";
    case PS_SYS_ABOUT:
        return "About";
    default:
        return "System Settings";
    }
}

void ps_system_build_page(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_system_section section) {
    if (!parent || !ctx)
        return;
    switch (section) {
    case PS_SYS_PRINTERS:
        printers_page(parent, ctx);
        break;
    case PS_SYS_NETWORK:
        ps_system_build_network_page(parent, ctx);
        break;
    case PS_SYS_DISPLAY:
        ps_system_build_display_page(parent, ctx);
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
        ps_system_build_updates_page(parent, ctx);
        break;
    case PS_SYS_ABOUT:
        ps_system_build_about_page(parent, ctx);
        break;
    default:
        break;
    }
}
