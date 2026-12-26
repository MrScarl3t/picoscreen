/*
 * Purpose: Maintenance, Backup & Restore, and Help & Guide System subpages.
 * Ownership: Appends content to caller's body; service counters live in the model.
 * Threading: Single UI thread; confirmations and actions run in LVGL callbacks.
 * Lifetime: LVGL-owned widgets; no heap; static item tables only.
 * Related: ui/screens/ps_system_pages.h, ui/screens/ps_system_recovery.c,
 * ui/widgets/ps_ui_widgets.h, ui/widgets/ps_ui_modal.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_guide_tour.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct maint_item {
    ps_tr_key name;
    ps_tr_key description;
    int32_t interval;
} maint_item;

static const maint_item s_maint[] = {
    {PS_TR_maint_carbon_filter, PS_TR_maint_service_instructions, 250},
    {PS_TR_maint_nozzle_inspection, PS_TR_maint_service_instructions, 150},
    {PS_TR_maint_motion_lubrication, PS_TR_maint_service_instructions, 300},
};

static void add_heading(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_label(body, text, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(label, ps_ui_m3_font_base(12));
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
    int32_t language = ps_ui_model_get()->language;
    char message[160];
    snprintf(message, sizeof(message), "%s\n%s", ps_tr(s_maint[index].name, language),
             ps_tr(s_maint[index].description, language));
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(confirm_service_completed), message,
                            PS_UI_TR(confirm), PS_UI_TR(cancel), mark_confirm,
                            (void *)(intptr_t)index);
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
        int32_t language = ctx->model->language;
        add_heading(card.body, ps_tr(s_maint[i].name, language));
        char text[96];
        snprintf(text, sizeof(text), PS_UI_TR(maint_hours_format), (int)hours, (int)interval);
        ps_sys_note(card.body, text);
        if (hours >= interval)
            (void)ps_ui_chip(card.body, PS_UI_TR(service_due), PS_UI_M3_ROLE_WARNING,
                             PS_UI_M3_ROLE_ON_WARNING);
        snprintf(text, sizeof(text), PS_UI_TR(maint_hours_remaining_format), (int)remaining);
        ps_sys_info(card.body, PS_UI_TR(metric_remaining), text);
        lv_obj_t *bar = ps_ui_m3_bar_create(card.body);
        lv_bar_set_range(bar, 0, interval);
        lv_bar_set_value(bar, hours > interval ? interval : hours, LV_ANIM_OFF);
        if (ps_policy_setting_key_allowed(maint_setting_key(i))) {
            ps_sys_action(card.body, PS_UI_TR(mark_serviced), mark_pressed, (void *)(intptr_t)i,
                          PS_UI_M3_BUTTON_TONAL);
        }
    }
}

static void export_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_config_ui())
        return;
    bool ok = ps_sys_request_action(PS_UI_ACTION_EXPORT_SETTINGS, 0);
    ps_ui_toast_show(ok ? PS_UI_TR(event_preferences_exported) : PS_UI_TR(event_export_failed),
                     2400, !ok);
    ps_sys_refresh_async();
}

static void import_confirm(void *user_data) {
    (void)user_data;
    if (!ps_policy_allow_config_ui())
        return;
    bool ok = ps_sys_request_action(PS_UI_ACTION_IMPORT_SETTINGS, 0);
    ps_ui_toast_show(ok ? PS_UI_TR(event_preferences_restored) : PS_UI_TR(event_restore_failed),
                     2400, !ok);
    ps_sys_refresh_async();
}

static void import_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_config_ui())
        return;
    ps_ui_m3_confirm_dialog(
        ps_ui_layer(), PS_UI_TR(restore_preferences_title), PS_UI_TR(restore_preferences_body),
        PS_UI_TR(restore_preferences_action), PS_UI_TR(cancel), import_confirm, NULL);
}

static void reset_confirm(void *user_data) {
    (void)user_data;
    if (!ps_policy_allow_config_ui())
        return;
    bool ok = ps_sys_request_action(PS_UI_ACTION_RESET_SETTINGS, 0);
    ps_ui_toast_show(ok ? PS_UI_TR(event_preferences_reset) : PS_UI_TR(event_reset_failed), 2400,
                     !ok);
    ps_sys_refresh_async();
}

static void reset_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_config_ui())
        return;
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(reset_ui_preferences_title),
                            PS_UI_TR(reset_ui_preferences_body), PS_UI_TR(reset_preferences_action),
                            PS_UI_TR(cancel), reset_confirm, NULL);
}

void ps_system_build_backup_page(lv_obj_t *body, const ps_ui_ctx *ctx) {
    (void)ctx;
    if (!body)
        return;
    if (!ps_policy_allow_config_ui()) {
        ps_card_parts card = ps_sys_card(body);
        add_heading(card.body, PS_UI_TR(settings_backup_heading));
        ps_sys_note(card.body, PS_UI_TR(config_backup_disabled));
        return;
    }
    ps_card_parts export_card = ps_sys_card(body);
    add_heading(export_card.body, PS_UI_TR(settings_backup_heading));
    ps_sys_note(export_card.body, PS_UI_TR(export_preferences_note));
    ps_sys_action(export_card.body, PS_UI_TR(export_settings_action), export_pressed, NULL,
                  PS_UI_M3_BUTTON_TONAL);

    ps_card_parts restore_card = ps_sys_card(body);
    add_heading(restore_card.body, PS_UI_TR(restore_settings_heading));
    ps_sys_note(restore_card.body, PS_UI_TR(restore_preferences_note));
    ps_sys_action(restore_card.body, PS_UI_TR(restore_settings_heading), import_pressed, NULL,
                  PS_UI_M3_BUTTON_OUTLINED);

    ps_card_parts reset_card = ps_sys_card(body);
    add_heading(reset_card.body, PS_UI_TR(factory_defaults_heading));
    ps_sys_note(reset_card.body, PS_UI_TR(reset_ui_note));
    ps_sys_action(reset_card.body, PS_UI_TR(reset_ui_preferences_action), reset_pressed, NULL,
                  PS_UI_M3_BUTTON_OUTLINED);
}

typedef struct guide_entry {
    ps_tr_key title;
    ps_tr_key description;
    ps_system_section target;
} guide_entry;

static const guide_entry s_guide[] = {
    {PS_TR_guide_connect_printer_title, PS_TR_guide_connect_printer_desc, PS_SYS_PRINTERS},
    {PS_TR_guide_configure_hardware_title, PS_TR_guide_configure_hardware_desc, PS_SYS_MMU},
    {PS_TR_guide_choose_profile_title, PS_TR_guide_choose_profile_desc, PS_SYS_ABOUT},
    {PS_TR_guide_setup_safety_title, PS_TR_guide_setup_safety_desc, PS_SYS_SAFETY},
    {PS_TR_guide_recover_fault_title, PS_TR_guide_recover_fault_desc, PS_SYS_RELIABILITY},
    {PS_TR_guide_backup_preferences_title, PS_TR_guide_backup_preferences_desc, PS_SYS_BACKUP},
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
    const ps_ui_model *model = ps_ui_model_get();
    int32_t language = model ? model->language : 0;
    ps_card_parts tips = ps_sys_card(body);
    add_heading(tips.body, PS_UI_TR(quick_tour_heading));
    ps_sys_note(tips.body, PS_UI_TR(quick_tour_note));
    ps_sys_action(tips.body, PS_UI_TR(start_tour_action), tips_open_pressed, NULL,
                  PS_UI_M3_BUTTON_FILLED);
    add_heading(body, PS_UI_TR(setup_checklist_heading));
    for (size_t i = 0; i < sizeof(s_guide) / sizeof(s_guide[0]); i++) {
        if (s_guide[i].target == PS_SYS_BACKUP && !ps_policy_allow_config_ui())
            continue;
        if (s_guide[i].target == PS_SYS_PRINTERS && !ps_policy_allow_printers_edit())
            continue;
        if (s_guide[i].target == PS_SYS_ABOUT && !ps_policy_allow_dev_mode())
            continue;
        ps_card_parts card = ps_sys_card(body);
        lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_pad(card.body, 0, 0, ps_ui_m3_space(2));
        lv_obj_t *info = ps_ui_col(card.body);
        lv_obj_set_flex_grow(info, 1);
        ps_ui_pad(info, 0, ps_ui_m3_space(1), 0);
        lv_obj_t *title = ps_sys_heading(info, ps_tr(s_guide[i].title, language));
        lv_obj_set_width(title, LV_PCT(100));
        ps_sys_note(info, ps_tr(s_guide[i].description, language));
        ps_sys_action(card.body, PS_UI_TR(open_action), guide_open_pressed,
                      (void *)(intptr_t)s_guide[i].target, PS_UI_M3_BUTTON_TONAL);
    }
}
