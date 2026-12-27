/*
 * Purpose: Builds the System Safety & UI Behavior page: e-stop, touch lock, faults, logs, language.
 * Ownership: Appends LVGL content to caller's container; settings state lives in model/ps_ui.
 * Threading: Single UI thread only; setting rebuilds defer via lv_async_call.
 * Lifetime: Radio groups and controls are owned by the subpage container.
 * Related: ui/screens/ps_system_safety.h, ps_system_pages.c, ps_modal_reset.h
 */
#include "ui/screens/ps_system_safety.h"

#include "config/ps_policy.h"
#include "core/ps_i18n.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_reset.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/widgets/ps_ui_widgets.h"

static void refresh_async(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
}
static void estop_selected(void *user) {
    int32_t index = (int32_t)(intptr_t)user;
    if (index < 0 || index > 2)
        index = 0;
    ps_ui_notify_setting(PS_UI_SETTING_ESTOP_MODE, index);
    lv_async_call(refresh_async, NULL);
}
static void touch_lock_selected(void *user) {
    static const int32_t holds[] = {2000, 3000};
    int32_t index = (int32_t)(intptr_t)user;
    int32_t value = holds[index == 1 ? 1 : 0];
    ps_ui_notify_setting(PS_UI_SETTING_TOUCH_LOCK_HOLD_MS, value);
    lv_async_call(refresh_async, NULL);
}
static void fault_selected(void *user) {
    int32_t index = (int32_t)(intptr_t)user;
    if (index < 0 || index > 3)
        index = 1;
    ps_ui_notify_setting(PS_UI_SETTING_FAULT_ATTENTION, index);
    lv_async_call(refresh_async, NULL);
}
static void rebuild_language_async(void *unused) {
    (void)unused;
    ps_ui_rebuild();
}
static void language_selected(void *user) {
    int32_t index = (int32_t)(intptr_t)user;
    if (index < 0 || index > 4)
        index = 0;
    ps_ui_notify_setting(PS_UI_SETTING_LANGUAGE, index);
    lv_async_call(rebuild_language_async, NULL);
}
static void sleep_selected(void *user) {
    int32_t index = (int32_t)(intptr_t)user;
    ps_ui_notify_setting(PS_UI_SETTING_AUTO_SLEEP, ps_sys_sleep_seconds(index));
    lv_async_call(refresh_async, NULL);
}
static void wizard_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_wizard())
        return;
    if (!ps_ui_request_action(PS_UI_ACTION_OPEN_SETUP_WIZARD, 0))
        ps_ui_toast_show(PS_UI_TR(setup_failed), 2500, false);
}
static void section_pressed(lv_event_t *e) {
    ps_system_section section = (ps_system_section)(intptr_t)lv_event_get_user_data(e);
    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), section);
}

static void radio_row(lv_obj_t *body, const char *title, const char *key, const char *const *labels,
                      uint32_t count, uint32_t active, void (*activate)(void *)) {
    lv_obj_t *label = ps_ui_label(body, title, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(label, ps_ui_m3_font_base(12));
    ps_sys_describe(label, ps_sys_description(key));
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_radio_group *group = ps_ui_m3_radio_group_create(row);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *radio = ps_ui_m3_radio_create(row, group, labels[i], i == active, false, activate,
                                                (void *)(uintptr_t)i);
        ps_modal_reset_attach(radio, title, key, NULL);
    }
}

void ps_system_build_safety_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    ps_card_parts card = ps_sys_card(parent);
    (void)ps_sys_heading(card.body, PS_UI_TR(safety));
    if (ps_policy_setting_key_allowed("ui.estop_mode")) {
        int32_t estop_mode = (m->estop_mode >= 0 && m->estop_mode <= 2) ? m->estop_mode : 0;
        const char *const estop_modes[] = {PS_UI_TR(prompt), PS_UI_TR(safe), PS_UI_TR(hard)};
        radio_row(card.body, PS_UI_TR(estop_behavior), "ui.estop_mode", estop_modes, 3,
                  (uint32_t)estop_mode, estop_selected);
        ps_sys_note(card.body, PS_UI_TR(estop_explanation));
    }
    if (ps_policy_setting_key_allowed("ui.touch_lock_hold_ms")) {
        int32_t hold = m->touch_lock_hold_ms == 3000 ? 1 : 0;
        static const char *const hold_modes[] = {"2s", "3s"};
        radio_row(card.body, PS_UI_TR(touch_lock_hold), "ui.touch_lock_hold_ms", hold_modes, 2,
                  (uint32_t)hold, touch_lock_selected);
    }
    if (ps_policy_setting_key_allowed("ui.fault_attention")) {
        int32_t fault =
            (m->fault_attention >= 0 && m->fault_attention <= 3) ? m->fault_attention : 1;
        const char *const fault_modes[] = {PS_UI_TR(off), PS_UI_TR(steady), PS_UI_TR(three_pulses),
                                           PS_UI_TR(glow)};
        radio_row(card.body, PS_UI_TR(fault_attention), "ui.fault_attention", fault_modes, 4,
                  (uint32_t)fault, fault_selected);
    }
    card = ps_sys_card(parent);
    (void)ps_sys_heading(card.body, PS_UI_TR(app));
    if (ps_policy_setting_key_allowed("ui.language")) {
        int32_t language = (m->language >= 0 && m->language <= 4) ? m->language : 0;
        static const char *const langs[] = {"EN", "NL", "DE", "FR", "ES"};
        radio_row(card.body, PS_TR(language, language), "ui.language", langs, 5, (uint32_t)language,
                  language_selected);
    }
    if (ps_policy_allow_wizard())
        ps_sys_action(card.body, PS_TR(setup, m->language), wizard_pressed, NULL,
                      PS_UI_M3_BUTTON_OUTLINED);
    card = ps_sys_card(parent);
    (void)ps_sys_heading(card.body, PS_UI_TR(links));
    ps_sys_action(card.body, PS_UI_TR(reliability_recovery), section_pressed,
                  (void *)(intptr_t)PS_SYS_RELIABILITY, PS_UI_M3_BUTTON_OUTLINED);

    if (ps_policy_setting_key_allowed("display.auto_sleep")) {
        ps_card_parts sleep_card = ps_sys_card(parent);
        const char *const delays[] = {PS_UI_TR(off), "1m", "3m", "5m", "10m", "15m", "30m"};
        int32_t sleep_index = ps_sys_sleep_index(m->auto_sleep);
        uint32_t sleep_active = sleep_index < 0 ? 7u : (uint32_t)sleep_index;
        radio_row(sleep_card.body, PS_UI_TR(auto_sleep), "display.auto_sleep", delays, 7,
                  sleep_active, sleep_selected);
        ps_sys_sleep_custom_note(sleep_card.body, m->auto_sleep);
        ps_sys_note(sleep_card.body,
                    ps_policy_allow_config_ui() ? PS_UI_TR(applies_saves) : PS_UI_TR(applies));
    }
}
