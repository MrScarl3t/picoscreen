/*
 * Purpose: Builds the System Safety & UI Behavior page: e-stop, touch lock, faults, logs, language.
 * Ownership: Appends LVGL content to caller's container; settings state lives in model/ps_ui.
 * Threading: Single UI thread only; setting rebuilds defer via lv_async_call.
 * Lifetime: All widgets are LVGL-owned by the subpage container; no heap state.
 * Related: ui/screens/ps_system_safety.h, ps_system_pages.c, ps_modal_reset.h
 */
#include "ui/screens/ps_system_safety.h"

#include "config/ps_policy.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_reset.h"
#include "ui/screens/ps_system_pages.h"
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
static void wizard_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_wizard())
        return;
    if (!ps_ui_request_action(PS_UI_ACTION_OPEN_SETUP_WIZARD, 0))
        ps_ui_toast_show("Setup wizard could not be opened.", 2500, false);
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

void ps_system_build_safety_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    ps_card_parts card = ps_sys_card(parent);
    if (ps_policy_setting_key_allowed("ui.estop_mode")) {
        int32_t estop_mode = (m->estop_mode >= 0 && m->estop_mode <= 2) ? m->estop_mode : 0;
        static const char *const estop_modes[] = {"Prompt", "Safe", "Hard"};
        lv_obj_t *estop_seg = segment_row(card.body, "E-Stop behavior", estop_modes, 3,
                                          (uint32_t)estop_mode, estop_selected);
        ps_modal_reset_attach_segment(estop_seg, "E-Stop behavior", "ui.estop_mode", NULL);
        ps_sys_note(card.body, "Prompt confirms first; Safe pauses and cools down; Hard disables "
                               "instantly.");
    }
    if (ps_policy_setting_key_allowed("ui.touch_lock_hold_ms")) {
        int32_t hold = m->touch_lock_hold_ms == 3000 ? 1 : 0;
        static const char *const hold_modes[] = {"2s", "3s"};
        lv_obj_t *hold_seg = segment_row(card.body, "Touch lock hold time", hold_modes, 2,
                                         (uint32_t)hold, touch_lock_selected);
        ps_modal_reset_attach_segment(hold_seg, "Touch lock hold time", "ui.touch_lock_hold_ms",
                                      NULL);
    }
    if (ps_policy_setting_key_allowed("ui.fault_attention")) {
        int32_t fault =
            (m->fault_attention >= 0 && m->fault_attention <= 3) ? m->fault_attention : 1;
        static const char *const fault_modes[] = {"Off", "Steady", "3 pulses", "Glow"};
        lv_obj_t *fault_seg = segment_row(card.body, "Fault attention", fault_modes, 4,
                                          (uint32_t)fault, fault_selected);
        ps_modal_reset_attach_segment(fault_seg, "Fault attention", "ui.fault_attention", NULL);
    }
    if (ps_policy_setting_key_allowed("ui.log_level")) {
        int32_t log_level = (m->log_level >= 0 && m->log_level <= 4) ? m->log_level : 2;
        static const char *const log_modes[] = {"TRACE", "DEBUG", "INFO", "WARN", "ERROR"};
        lv_obj_t *log_seg = segment_row(card.body, "Log verbosity", log_modes, 5,
                                        (uint32_t)log_level, log_selected);
        ps_modal_reset_attach_segment(log_seg, "Log verbosity", "ui.log_level", NULL);
        if (log_level <= 1) {
            lv_obj_t *note = ps_ui_caption(
                card.body, "TRACE/DEBUG is verbose; enable only while troubleshooting.",
                M3E_ROLE_WARNING);
            lv_obj_set_width(note, LV_PCT(100));
            lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
            ps_ui_text_font(note, &lv_font_montserrat_10);
        } else {
            ps_sys_note(card.body, "WARN/ERROR keep logs small; INFO is recommended daily.");
        }
    }
    if (ps_policy_setting_key_allowed("ui.language")) {
        int32_t language = (m->language >= 0 && m->language <= 4) ? m->language : 0;
        static const char *const langs[] = {"EN", "NL", "DE", "FR", "ES"};
        lv_obj_t *lang_seg =
            segment_row(card.body, "Language", langs, 5, (uint32_t)language, language_selected);
        ps_modal_reset_attach_segment(lang_seg, "Language", "ui.language", NULL);
    }
    if (ps_policy_allow_wizard())
        ps_sys_action(card.body, "Launch Setup Wizard", wizard_pressed, NULL, M3E_BUTTON_OUTLINED);
    ps_sys_action(card.body, "Reliability & Recovery", section_pressed,
                  (void *)(intptr_t)PS_SYS_RELIABILITY, M3E_BUTTON_OUTLINED);

    if (ps_policy_setting_key_allowed("display.auto_sleep")) {
        ps_card_parts sleep_card = ps_sys_card(parent);
        static const char *const delays[] = {"Never", "5m", "10m", "30m"};
        uint32_t sleep_active = (uint32_t)ps_sys_sleep_index(m->auto_sleep);
        lv_obj_t *sleep_seg =
            segment_row(sleep_card.body, "Auto-sleep", delays, 4, sleep_active, sleep_selected);
        ps_modal_reset_attach_segment(sleep_seg, "Auto-sleep", "display.auto_sleep", NULL);
        ps_sys_note(sleep_card.body, ps_policy_allow_config_ui()
                                         ? "Applies immediately and saves to picoscreen.cfg."
                                         : "Applies immediately.");
    }
}
