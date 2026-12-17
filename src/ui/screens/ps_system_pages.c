/*
 * Purpose: Interactive System subpages (printers, safety, MMU, health) plus the page dispatch.
 * Ownership: Appends content to caller's container; settings notify the app.
 * Threading: Single UI thread only; settings state lives in model/ps_ui.
 * Lifetime: All widgets are LVGL-owned by the subpage container.
 * Related: ui/screens/ps_system.c, ps_system_display.c, ps_system_pages_info.c
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_system_printers.h"
#include "ui/screens/ps_system_safety.h"
#if PS_TIER_ID >= 3
static void intent_pressed(lv_event_t *e) {
    ps_command_intent intent = ps_intent_make((ps_intent_kind)(intptr_t)lv_event_get_user_data(e));
    (void)ps_ui_intent_submit(intent);
}
#endif
static void section_pressed(lv_event_t *e) {
    ps_system_section section = (ps_system_section)(intptr_t)lv_event_get_user_data(e);
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), section);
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
    ps_sys_action(card.body, "Maintenance", section_pressed, (void *)(intptr_t)PS_SYS_MAINTENANCE,
                  M3E_BUTTON_OUTLINED);
}

const char *ps_system_section_title(ps_system_section section) {
    switch (section) {
    case PS_SYS_PRINTERS:
        return "Printers";
    case PS_SYS_NETWORK:
        return "Network, IP & Custom DNS";
    case PS_SYS_DISPLAY:
        return "Display & Theme";
    case PS_SYS_SAFETY:
        return "Safety & UI Behavior";
    case PS_SYS_MMU:
        return "AFC / MMU Settings";
    case PS_SYS_HEALTH:
        return "Host SBC Health";
    case PS_SYS_RELIABILITY:
        return "Reliability & recovery";
    case PS_SYS_MAINTENANCE:
        return "Maintenance";
    case PS_SYS_BACKUP:
        return "Backup & restore";
    case PS_SYS_GUIDE:
        return "Help & setup guide";
    case PS_SYS_UPDATES:
        return "Software Updates";
    case PS_SYS_ABOUT:
        return "About PicoScreen";
    default:
        return "System Settings";
    }
}

static bool section_allowed(ps_system_section section) {
    if (section == PS_SYS_PRINTERS)
        return ps_policy_allow_printers_edit();
    if (section == PS_SYS_NETWORK)
        return ps_policy_allow_network_edit();
    if (section == PS_SYS_UPDATES)
        return ps_policy_allow_updates_ui();
    if (section == PS_SYS_BACKUP)
        return ps_policy_allow_config_ui();
    return true;
}

void ps_system_build_page(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_system_section section) {
    if (!parent || !ctx)
        return;
    if (!section_allowed(section)) {
        ps_card_parts card = ps_sys_card(parent);
        ps_sys_note(card.body, "This section is disabled by OEM policy.");
        return;
    }
    switch (section) {
    case PS_SYS_PRINTERS:
        ps_system_build_printers_page(parent, ctx);
        break;
    case PS_SYS_NETWORK:
        ps_system_build_network_page(parent, ctx);
        break;
    case PS_SYS_DISPLAY:
        ps_system_build_display_page(parent, ctx);
        break;
    case PS_SYS_SAFETY:
        ps_system_build_safety_page(parent, ctx);
        break;
    case PS_SYS_MMU:
        mmu_page(parent, ctx);
        break;
    case PS_SYS_HEALTH:
        health_page(parent, ctx);
        break;
    case PS_SYS_RELIABILITY:
        ps_system_build_recovery_page(parent, ctx);
        break;
    case PS_SYS_MAINTENANCE:
        ps_system_build_maintenance_page(parent, ctx);
        break;
    case PS_SYS_BACKUP:
        ps_system_build_backup_page(parent, ctx);
        break;
    case PS_SYS_GUIDE:
        ps_system_build_guide_page(parent, ctx);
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
