/*
 * Purpose: Interactive System subpages (printers, safety, MMU, health) plus the page dispatch.
 * Ownership: Appends content to caller's container; settings notify the app.
 * Threading: Single UI thread only; settings state lives in model/ps_ui.
 * Lifetime: All widgets are LVGL-owned by the subpage container.
 * Related: ui/screens/ps_system.c, ps_system_display.c, ps_system_pages_info.c
 */
#include "ui/screens/ps_system_pages.h"

#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_system_printers.h"
#include "ui/screens/ps_system_safety.h"
#include "ui/widgets/ps_ui_widgets.h"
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
        return PS_UI_TR(connected);
    case PS_LINK_CONNECTING:
        return PS_UI_TR(connecting);
    case PS_LINK_STALE:
        return PS_UI_TR(stale);
    default:
        return PS_UI_TR(offline);
    }
}
#if PS_TIER_ID >= 3
static bool mmu_unload_allowed(const ps_ui_model *m) {
    return m != NULL && (m->caps.flags & PS_CAP_FILAMENT_MACROS) != 0 &&
           m->link_state == PS_LINK_LIVE && !m->link_stale && m->control_enabled &&
           ps_ui_intent_control() && ps_policy_setting_key_allowed("modules.mmu");
}

static bool mmu_unload_policy_allowed(void) {
    return ps_policy_setting_key_allowed("modules.mmu");
}
#endif

static void mmu_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    bool mmu = (m->caps.flags & PS_CAP_MMU) != 0;
    bool afc = (m->caps.flags & PS_CAP_AFC) != 0;
    ps_card_parts card = ps_sys_card(parent);
    ps_sys_info(card.body, PS_UI_TR(mode_label),
                mmu ? PS_UI_TR(mmu_changer)
                    : (afc ? PS_UI_TR(afc_changer) : PS_UI_TR(direct_1to1)));
    if (!mmu && !afc)
        return;
#if PS_TIER_ID >= 3
    char text[64];
    snprintf(text, sizeof(text), "%u", (unsigned)m->spools.lane_count);
    ps_sys_info(card.body, PS_UI_TR(lanes_label), text);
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
    if (m->spools.active_id != 0) {
        bool ready = mmu_unload_allowed(m);
        lv_obj_t *action =
            ps_sys_action(card.body, PS_UI_TR(unload_active_spool), intent_pressed,
                          (void *)(intptr_t)PS_INTENT_SPOOL_UNLOAD, PS_UI_M3_BUTTON_OUTLINED);
        if (!ready) {
            bool locked = false;
            (void)ps_sys_policy_gate(action, false, &locked);
            ps_sys_note(card.body, mmu_unload_policy_allowed() ? PS_UI_TR(controls_locked)
                                                               : PS_UI_TR(locked_controls));
        }
    } else {
        ps_sys_info(card.body, PS_UI_TR(active_spool_label), PS_UI_TR(impact_none));
    }
#else
    ps_sys_info(card.body, PS_UI_TR(lanes_label), "1");
    ps_sys_info(card.body, PS_UI_TR(active_spool_label), PS_UI_TR(impact_none));
#endif
    ps_card_parts path = ps_sys_card(parent);
    ps_sys_heading(path.body, PS_UI_TR(path_status_title));
    ps_sys_info(path.body, PS_UI_TR(path_prep), PS_UI_TR(path_no_sensor_data));
    ps_sys_info(
        path.body, PS_UI_TR(path_hub),
        mmu ? PS_UI_TR(path_mmu_detected)
            : ((m->caps.flags & PS_CAP_AFC) ? PS_UI_TR(path_afc_detected) : PS_UI_TR(unavailable)));
    char tools[32];
    snprintf(tools, sizeof(tools), PS_UI_TR(configured_format),
             (unsigned)(m->toolheads ? m->toolheads : 1));
    ps_sys_info(path.body, PS_UI_TR(path_tool), tools);
    ps_sys_info(path.body, PS_UI_TR(path_buffer), PS_UI_TR(path_no_sensor_data));
}

static void host_metrics(lv_obj_t *body, const ps_host_metrics *m) {
    char text[64];
    if (m->valid & PS_HOST_METRIC_CPU) {
        snprintf(text, sizeof(text), "%u%%", m->cpu_pct);
        ps_ui_stat_bar_row(body, PS_UI_TR(dev_cpu), text, m->cpu_pct);
    } else {
        ps_ui_kv_row(body, PS_UI_TR(dev_cpu), "--");
    }
    if ((m->valid & PS_HOST_METRIC_RAM) && m->ram_total_mib) {
        snprintf(text, sizeof(text), PS_UI_TR(ram_mib_format), m->ram_used_mib, m->ram_total_mib);
        int32_t used = (int32_t)((uint64_t)m->ram_used_mib * 100 / m->ram_total_mib);
        ps_ui_stat_bar_row(body, PS_UI_TR(dev_ram), text, used);
    } else {
        ps_ui_kv_row(body, PS_UI_TR(dev_ram), "--");
    }
    if ((m->valid & PS_HOST_METRIC_STORAGE) && m->storage_total_gib) {
        snprintf(text, sizeof(text), PS_UI_TR(storage_free_format), m->storage_free_gib,
                 m->storage_total_gib);
        int32_t used = 100 - (int32_t)((uint64_t)m->storage_free_gib * 100 / m->storage_total_gib);
        ps_ui_stat_bar_row(body, PS_UI_TR(storage_label), text, used);
    } else {
        ps_ui_kv_row(body, PS_UI_TR(storage_label), "--");
    }
    snprintf(text, sizeof(text), PS_UI_TR(uptime_format), m->uptime_s / 3600,
             m->uptime_s / 60 % 60);
    ps_ui_kv_row(body, PS_UI_TR(uptime_label), m->valid & PS_HOST_METRIC_UPTIME ? text : "--");
}

static void health_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    char text[32];
    ps_card_parts maintenance = ps_sys_card(parent);
    lv_obj_t *row = ps_ui_row(maintenance.body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(2));
    lv_obj_t *title = ps_sys_heading(row, PS_UI_TR(maintenance));
    lv_obj_set_flex_grow(title, 1);
    lv_obj_set_width(title, 0);
    if (m->maint_carbon_h >= 250 || m->maint_nozzle_h >= 150 || m->maint_lube_h >= 300)
        ps_ui_chip(row, PS_UI_TR(service_due), PS_UI_M3_ROLE_WARNING, PS_UI_M3_ROLE_ON_WARNING);
    ps_sys_action(row, PS_UI_TR(open_action), section_pressed, (void *)(intptr_t)PS_SYS_MAINTENANCE,
                  PS_UI_M3_BUTTON_OUTLINED);
    ps_card_parts host = ps_sys_card(parent);
    ps_sys_heading(host.body, PS_UI_TR(host_sbc_health));
    host_metrics(host.body, &m->host_metrics);
    bool good = m->link_state == PS_LINK_LIVE && (m->mcu_temp_valid || m->host_temp_valid);
    ps_card_parts card = ps_sys_card(parent);
    ps_sys_info(card.body, PS_UI_TR(status_label), good ? PS_UI_TR(good) : PS_UI_TR(no_data));
    ps_sys_info(card.body, PS_UI_TR(link), link_name(m));
    if (m->mcu_temp_valid)
        snprintf(text, sizeof(text), "%.0f°C", (double)m->mcu_temp_c);
    else
        snprintf(text, sizeof(text), "%s", PS_UI_TR(no_data));
    ps_sys_info(card.body, PS_UI_TR(mcu_temp_label), text);
    if (m->host_temp_valid)
        snprintf(text, sizeof(text), "%.0f°C", (double)m->host_temp_c);
    else
        snprintf(text, sizeof(text), "%s", PS_UI_TR(no_data));
    ps_sys_info(card.body, PS_UI_TR(host_temp_label), text);
    snprintf(text, sizeof(text), "%u", (unsigned)m->caps.object_count);
    ps_sys_info(card.body, PS_UI_TR(objects_label), text);
    if (!good)
        ps_sys_note(card.body, PS_UI_TR(host_health_reason));
}

const char *ps_system_section_title(ps_system_section section) {
    switch (section) {
    case PS_SYS_PRINTERS:
        return PS_UI_TR(printers);
    case PS_SYS_NETWORK:
        return PS_UI_TR(network);
    case PS_SYS_DISPLAY:
        return PS_UI_TR(display_theme);
    case PS_SYS_SAFETY:
        return PS_UI_TR(safety_behavior);
    case PS_SYS_MMU:
        return PS_UI_TR(mmu_settings);
    case PS_SYS_HEALTH:
        return PS_UI_TR(host_sbc_health);
    case PS_SYS_RELIABILITY:
        return PS_UI_TR(recovery_lower);
    case PS_SYS_MAINTENANCE:
        return PS_UI_TR(maintenance);
    case PS_SYS_BACKUP:
        return PS_UI_TR(backup_restore);
    case PS_SYS_GUIDE:
        return PS_UI_TR(help_setup);
    case PS_SYS_UPDATES:
        return PS_UI_TR(software_updates);
    case PS_SYS_ABOUT:
        return PS_UI_TR(about_picoscreen);
    default:
        return PS_UI_TR(system_settings);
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
        ps_sys_note(card.body, PS_UI_TR(section_disabled_policy));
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
