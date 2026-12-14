/*
 * Purpose: Informational System subpages: Moonraker updates and About/version details.
 * Ownership: Appends content to the caller's subpage container; owns no retained widgets.
 * Threading: Single UI thread only; update clicks submit intents inline.
 * Lifetime: All widgets are LVGL-owned by the subpage container.
 * Related: ui/screens/ps_system_pages.c, ps_system_pages_int.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_dev.h"
#include "ui/screens/ps_system_pages_int.h"

static void backup_pressed(lv_event_t *e) {
    (void)e;
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_BACKUP);
}

static void version_pressed(lv_event_t *e) {
    (void)e;
    ps_dev_version_tap();
}

#if PS_TIER_ID >= 4
static void update_pressed(lv_event_t *e) {
    const char *name = (const char *)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_update_component(name));
}
#endif

void ps_system_build_updates_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_sys_card(parent);
#if PS_TIER_ID >= 4
    const ps_update_status *updates = &ctx->model->updates;
    if (!updates->enabled || !updates->available) {
        ps_sys_info(card.body, "Status", "Up to date");
        ps_sys_note(card.body, "Moonraker update manager is not available.");
        return;
    }
    uint8_t pending = ps_updates_pending(updates);
    char status[32];
    if (pending > 0)
        snprintf(status, sizeof(status), "%u available", (unsigned)pending);
    else
        snprintf(status, sizeof(status), "Up to date");
    ps_sys_info(card.body, "Packages", status);
    for (uint8_t i = 0; i < updates->count && i < 6; i++) {
        const ps_update_component *component = &updates->components[i];
        char text[64];
        snprintf(text, sizeof(text), "%s  %s", component->current,
                 ps_update_state_name(component->state));
        ps_sys_info(card.body, component->name, text);
        if (component->state != PS_UPDATE_UP_TO_DATE) {
            char label[64];
            snprintf(label, sizeof(label), "Update %s", component->name);
            ps_sys_action(card.body, label, update_pressed, (void *)component->name,
                          M3E_BUTTON_TONAL);
        }
    }
#else
    (void)ctx;
    ps_sys_info(card.body, "Status", "Up to date");
    ps_sys_note(card.body, "The Moonraker update manager is not part of this build.");
#endif
}

void ps_system_build_about_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_sys_card(parent);
    char text[96];
    snprintf(text, sizeof(text), "v%s", PS_VERSION);
    lv_obj_t *version = m3e_button_create(card.body, text, M3E_BUTTON_TONAL);
    lv_obj_set_width(version, LV_PCT(100));
    ps_ui_dense(version);
    lv_obj_set_height(version, 40);
    lv_obj_set_ext_click_area(version, 4);
    lv_obj_add_event_cb(version, version_pressed, LV_EVENT_CLICKED, NULL);
    ps_sys_info(card.body, "Build tier", PS_TIER_NAME);
    ps_sys_info(card.body, "Firmware", ps_firmware_name(ctx->model->firmware));
    snprintf(text, sizeof(text), "%s:%u", ctx->model->snap.printer.host,
             (unsigned)ctx->model->snap.printer.port);
    ps_sys_info(card.body, "Moonraker", text);
    ps_sys_info(card.body, "UI", "LVGL 9.6 / m3e");
    ps_sys_note(card.body, "Backup picoscreen.cfg and the binary before upgrading.");
    ps_sys_note(card.body, "Maintenance notes live in docs/ARCHITECTURE.md.");
    ps_sys_action(card.body, "Backup & Restore", backup_pressed, NULL, M3E_BUTTON_TONAL);
}
