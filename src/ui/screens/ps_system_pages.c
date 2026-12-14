/*
 * Purpose: Interactive System subpages (printers, safety, MMU, health) plus the page dispatch.
 * Ownership: Appends content to caller's container; settings notify the app.
 * Threading: Single UI thread only; settings state lives in model/ps_ui.
 * Lifetime: All widgets are LVGL-owned by the subpage container.
 * Related: ui/screens/ps_system.c, ps_system_display.c, ps_system_pages_info.c
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"
static void refresh_async(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
}
static void estop_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 2)
        index = 0;
    ps_ui_notify_setting(PS_UI_SETTING_ESTOP_MODE, index);
    lv_async_call(refresh_async, NULL);
}
static void touch_lock_selected(lv_event_t *e) {
    static const int32_t holds[] = {2000, 3000};
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    int32_t value = holds[index == 1 ? 1 : 0];
    ps_ui_notify_setting(PS_UI_SETTING_TOUCH_LOCK_HOLD_MS, value);
    lv_async_call(refresh_async, NULL);
}
static void fault_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 3)
        index = 1;
    ps_ui_notify_setting(PS_UI_SETTING_FAULT_ATTENTION, index);
    lv_async_call(refresh_async, NULL);
}
static void log_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 4)
        index = 2;
    ps_ui_notify_setting(PS_UI_SETTING_LOG_LEVEL, index);
    lv_async_call(refresh_async, NULL);
}
static void language_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 4)
        index = 0;
    ps_ui_notify_setting(PS_UI_SETTING_LANGUAGE, index);
    lv_async_call(refresh_async, NULL);
}
static void sleep_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    ps_ui_notify_setting(PS_UI_SETTING_AUTO_SLEEP, ps_sys_sleep_seconds(index));
    lv_async_call(refresh_async, NULL);
}
static void intent_pressed(lv_event_t *e) {
    ps_command_intent intent = ps_intent_make((ps_intent_kind)(intptr_t)lv_event_get_user_data(e));
    (void)ps_ui_intent_submit(intent);
}
static void wizard_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_ui_request_action(PS_UI_ACTION_OPEN_SETUP_WIZARD, 0))
        ps_ui_toast_show("Setup wizard will be available in the next milestone.", 2500, false);
}
static void section_pressed(lv_event_t *e) {
    ps_system_section section = (ps_system_section)(intptr_t)lv_event_get_user_data(e);
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), section);
}

static lv_obj_t *segment_row(lv_obj_t *body, const char *title, const char *const *labels,
                             uint32_t count, uint32_t active, lv_event_cb_t cb) {
    lv_obj_t *label = ps_ui_label(body, title, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
    lv_obj_t *seg = ps_ui_segment(body, labels, count, active, cb);
    lv_obj_set_width(seg, LV_PCT(100));
    return seg;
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
    const ps_ui_model *m = ctx->model;
    int32_t estop_mode = (m->estop_mode >= 0 && m->estop_mode <= 2) ? m->estop_mode : 0;

    ps_card_parts card = ps_sys_card(parent);
    static const char *const estop_modes[] = {"Prompt", "Safe", "Hard"};
    (void)segment_row(card.body, "E-Stop behavior", estop_modes, 3, (uint32_t)estop_mode,
                      estop_selected);
    ps_sys_note(card.body, "Prompt confirms first; Safe pauses and cools down; Hard disables "
                           "instantly.");

    int32_t hold = m->touch_lock_hold_ms == 3000 ? 1 : 0;
    static const char *const hold_modes[] = {"2s", "3s"};
    (void)segment_row(card.body, "Touch lock hold time", hold_modes, 2, (uint32_t)hold,
                      touch_lock_selected);

    int32_t fault = (m->fault_attention >= 0 && m->fault_attention <= 3) ? m->fault_attention : 1;
    static const char *const fault_modes[] = {"Off", "Steady", "3 pulses", "Glow"};
    (void)segment_row(card.body, "Fault attention", fault_modes, 4, (uint32_t)fault,
                      fault_selected);

    int32_t log_level = (m->log_level >= 0 && m->log_level <= 4) ? m->log_level : 2;
    static const char *const log_modes[] = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR"};
    (void)segment_row(card.body, "Log verbosity", log_modes, 5, (uint32_t)log_level, log_selected);
    if (log_level <= 1) {
        lv_obj_t *note =
            ps_ui_caption(card.body, "TRACE/DEBUG is verbose; enable only while troubleshooting.",
                          M3E_ROLE_WARNING);
        lv_obj_set_width(note, LV_PCT(100));
        lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
        ps_ui_text_font(note, &lv_font_montserrat_10);
    } else {
        ps_sys_note(card.body, "WARN/ERROR keep logs small; INFO is recommended daily.");
    }

    int32_t language = (m->language >= 0 && m->language <= 4) ? m->language : 0;
    static const char *const langs[] = {"EN", "NL", "DE", "FR", "ES"};
    (void)segment_row(card.body, "Language", langs, 5, (uint32_t)language, language_selected);

    ps_sys_action(card.body, "Launch Setup Wizard", wizard_pressed, NULL, M3E_BUTTON_OUTLINED);
    ps_sys_action(card.body, "Reliability & Recovery", section_pressed,
                  (void *)(intptr_t)PS_SYS_RELIABILITY, M3E_BUTTON_OUTLINED);

    ps_card_parts sleep_card = ps_sys_card(parent);
    static const char *const delays[] = {"Never", "5m", "10m", "30m"};
    uint32_t sleep_active = (uint32_t)ps_sys_sleep_index(m->auto_sleep);
    (void)segment_row(sleep_card.body, "Auto-sleep", delays, 4, sleep_active, sleep_selected);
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
