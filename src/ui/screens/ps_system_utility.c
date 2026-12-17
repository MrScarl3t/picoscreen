/*
 * Purpose: Maintenance, Backup & Restore, and Help & Guide System subpages.
 * Ownership: Appends content to caller's body; service counters live in the model.
 * Threading: Single UI thread; confirmations and actions run in LVGL callbacks.
 * Lifetime: LVGL-owned widgets; no heap; static item tables only.
 * Related: ps_system_pages.h, ps_system_recovery.c, m3e_progress.h, m3e_modal.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_progress.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_guide_tour.h"
#include "ui/screens/ps_system_pages_int.h"

typedef struct maint_item {
    const char *name;
    const char *description;
    int32_t interval;
} maint_item;

static const maint_item s_maint[] = {
    {"Carbon filter", "Follow manufacturer service instructions.", 250},
    {"Nozzle inspection", "Follow manufacturer service instructions.", 150},
    {"Motion lubrication", "Follow manufacturer service instructions.", 300},
};

static void add_heading(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_label(body, text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
}

static int32_t model_hours(const ps_ui_model *model, int index) {
    if (index == 0)
        return model->maint_carbon_h;
    if (index == 1)
        return model->maint_nozzle_h;
    return model->maint_lube_h;
}

static const char *maint_setting_key(int index) {
    if (index == 0)
        return "maintenance.carbon_filter_hours";
    if (index == 1)
        return "maintenance.nozzle_inspection_hours";
    return "maintenance.motion_lubrication_hours";
}

static void mark_confirm(void *user_data) {
    int index = (int)(intptr_t)user_data;
    if (index < 0 || index > 2)
        return;
    ps_ui_notify_setting(PS_UI_SETTING_MARK_SERVICED, index);
    ps_sys_refresh_async();
}

static void mark_pressed(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 2 || !ps_policy_setting_key_allowed(maint_setting_key(index)))
        return;
    char message[160];
    snprintf(message, sizeof(message), "%s\n%s", s_maint[index].name, s_maint[index].description);
    m3e_confirm_dialog(ps_ui_layer(), "Confirm service completed?", message, "Confirm", "Cancel",
                       mark_confirm, (void *)(intptr_t)index);
}

void ps_system_build_maintenance_page(lv_obj_t *body, const ps_ui_ctx *ctx) {
    if (!body || !ctx || !ctx->model)
        return;
    for (int i = 0; i < 3; i++) {
        int32_t interval = s_maint[i].interval;
        int32_t hours = model_hours(ctx->model, i);
        if (hours < 0)
            hours = 0;
        int32_t remaining = interval > hours ? interval - hours : 0;

        ps_card_parts card = ps_sys_card(body);
        add_heading(card.body, s_maint[i].name);
        char text[96];
        snprintf(text, sizeof(text), "%d / %d print hours", (int)hours, (int)interval);
        ps_sys_note(card.body, text);
        if (hours >= interval)
            (void)ps_ui_chip(card.body, "Service due", M3E_ROLE_WARNING, M3E_ROLE_ON_WARNING);
        snprintf(text, sizeof(text), "%d h remaining", (int)remaining);
        ps_sys_info(card.body, "Remaining", text);
        lv_obj_t *bar = m3e_bar_create(card.body);
        lv_bar_set_range(bar, 0, interval);
        lv_bar_set_value(bar, hours > interval ? interval : hours, LV_ANIM_OFF);
        if (ps_policy_setting_key_allowed(maint_setting_key(i))) {
            ps_sys_action(card.body, "Mark serviced", mark_pressed, (void *)(intptr_t)i,
                          M3E_BUTTON_TONAL);
        }
    }
}

static void export_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_config_ui())
        return;
    bool ok = ps_sys_request_action(PS_UI_ACTION_EXPORT_SETTINGS, 0);
    ps_ui_toast_show(ok ? "Settings exported" : "Export unavailable", 2400, !ok);
    ps_sys_refresh_async();
}

static void import_confirm(void *user_data) {
    (void)user_data;
    if (!ps_policy_allow_config_ui())
        return;
    bool ok = ps_sys_request_action(PS_UI_ACTION_IMPORT_SETTINGS, 0);
    ps_ui_toast_show(ok ? "Settings restored" : "Restore unavailable", 2400, !ok);
    ps_sys_refresh_async();
}

static void import_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_config_ui())
        return;
    m3e_confirm_dialog(ps_ui_layer(), "Restore preferences?",
                       "Replace UI preferences from picoscreen.cfg.export? A pre-restore "
                       "backup is saved first. Printer firmware and printer.cfg are not modified.",
                       "Restore preferences", "Cancel", import_confirm, NULL);
}

static void reset_confirm(void *user_data) {
    (void)user_data;
    if (!ps_policy_allow_config_ui())
        return;
    bool ok = ps_sys_request_action(PS_UI_ACTION_RESET_SETTINGS, 0);
    ps_ui_toast_show(ok ? "Preferences reset" : "Reset unavailable", 2400, !ok);
    ps_sys_refresh_async();
}

static void reset_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_config_ui())
        return;
    m3e_confirm_dialog(ps_ui_layer(), "Reset UI preferences?",
                       "Restores default display and simulator settings. Does not change "
                       "printer firmware or clear active faults.",
                       "Reset preferences", "Cancel", reset_confirm, NULL);
}

void ps_system_build_backup_page(lv_obj_t *body, const ps_ui_ctx *ctx) {
    (void)ctx;
    if (!body)
        return;
    if (!ps_policy_allow_config_ui()) {
        ps_card_parts card = ps_sys_card(body);
        add_heading(card.body, "Settings backup");
        ps_sys_note(card.body,
                    "Configuration backup, restore, and reset are disabled by OEM policy.");
        return;
    }
    ps_card_parts export_card = ps_sys_card(body);
    add_heading(export_card.body, "Settings backup");
    ps_sys_note(export_card.body,
                "Export UI preferences to picoscreen.cfg.export. No API keys or printer "
                "commands are included.");
    ps_sys_action(export_card.body, "Export settings", export_pressed, NULL, M3E_BUTTON_TONAL);

    ps_card_parts restore_card = ps_sys_card(body);
    add_heading(restore_card.body, "Restore settings");
    ps_sys_note(restore_card.body,
                "Import preferences from picoscreen.cfg.export. Existing settings are "
                "replaced after confirmation and a backup is saved first.");
    ps_sys_action(restore_card.body, "Restore settings", import_pressed, NULL, M3E_BUTTON_OUTLINED);

    ps_card_parts reset_card = ps_sys_card(body);
    add_heading(reset_card.body, "Factory defaults");
    ps_sys_note(reset_card.body, "Reset UI settings only. Active printer faults remain latched.");
    ps_sys_action(reset_card.body, "Reset UI preferences", reset_pressed, NULL,
                  M3E_BUTTON_OUTLINED);
}

typedef struct guide_entry {
    const char *title;
    const char *description;
    ps_system_section target;
} guide_entry;

static const guide_entry s_guide[] = {
    {"Connect a printer",
     "Use Scan to discover sample Moonraker servers, or enter a host and port manually. "
     "Discovery and connection tests are simulated.",
     PS_SYS_PRINTERS},
    {"Configure hardware",
     "Use the external hardware simulator to set toolheads and heaters; configure filament "
     "routing only for supported addons.",
     PS_SYS_MMU},
    {"Choose a performance profile",
     "Start with Eco on low-memory hardware. Enable graphs and 3D only if needed. Unlock Dev by "
     "tapping the version five times.",
     PS_SYS_ABOUT},
    {"Set up safety",
     "Choose fault alert behavior, brightness, and touch lock duration. Test alerts before "
     "unattended use.",
     PS_SYS_SAFETY},
    {"Recover from a fault",
     "Inspect the actual machine, resolve the cause, and use Recovery. Acknowledging a warning "
     "never resumes a print.",
     PS_SYS_RELIABILITY},
    {"Back up preferences", "Export UI settings before changing display or network configuration.",
     PS_SYS_BACKUP},
};

static void guide_open_pressed(lv_event_t *e) {
    ps_system_section target = (ps_system_section)(intptr_t)lv_event_get_user_data(e);
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), target);
}

static void tips_open_pressed(lv_event_t *e) {
    (void)e;
    ps_guide_tour_open(ps_ui_layer());
}

void ps_system_build_guide_page(lv_obj_t *body, const ps_ui_ctx *ctx) {
    (void)ctx;
    if (!body)
        return;
    ps_card_parts tips = ps_sys_card(body);
    add_heading(tips.body, "Tips & Tricks Guide");
    ps_sys_note(tips.body,
                "Replay the 4-step walkthrough covering quick controls, smart navigation, power "
                "shortcuts, and safety & sleep.");
    ps_sys_action(tips.body, "Open Tips & Tricks Guide", tips_open_pressed, NULL,
                  M3E_BUTTON_FILLED);
    for (size_t i = 0; i < sizeof(s_guide) / sizeof(s_guide[0]); i++) {
        if (s_guide[i].target == PS_SYS_BACKUP && !ps_policy_allow_config_ui())
            continue;
        if (s_guide[i].target == PS_SYS_PRINTERS && !ps_policy_allow_printers_edit())
            continue;
        if (s_guide[i].target == PS_SYS_ABOUT && !ps_policy_allow_dev_mode())
            continue;
        ps_card_parts card = ps_sys_card(body);
        add_heading(card.body, s_guide[i].title);
        ps_sys_note(card.body, s_guide[i].description);
        ps_sys_action(card.body, "Open settings", guide_open_pressed,
                      (void *)(intptr_t)s_guide[i].target, M3E_BUTTON_TONAL);
    }
}
