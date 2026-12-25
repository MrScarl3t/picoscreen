/*
 * Purpose: Reliability & Recovery subpage: link status, recovery, reconnect, events.
 * Ownership: Appends content to caller's body; snapshot buffer is module-static.
 * Threading: Single UI thread; actions and refreshes run through LVGL callbacks.
 * Lifetime: LVGL-owned widgets; no heap; event snapshot uses static storage.
 * Related: ui/screens/ps_system_pages.h, ui/ps_ui_events.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "core/ps_time.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/widgets/ps_ui_widgets.h"

static const char *const s_retry_labels[] = {"3s", "5s", "10s", "20s"};
static const int32_t s_retry_values[] = {3, 5, 10, 20};
static ps_ui_event s_snapshot[PS_UI_EVENTS_MAX];
static bool s_refresh_queued;
static bool s_registering_observers;

static void recovery_refresh_async(void *unused) {
    (void)unused;
    s_refresh_queued = false;
    if (ps_system_section_current() == PS_SYS_RELIABILITY)
        ps_ui_refresh_screen();
}

static void recovery_subject_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    if (s_registering_observers || s_refresh_queued ||
        ps_system_section_current() != PS_SYS_RELIABILITY)
        return;
    s_refresh_queued = lv_async_call(recovery_refresh_async, NULL) == LV_RESULT_OK;
}

static void add_heading(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_label(body, text, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
}

static const char *link_status_text(const ps_ui_model *model) {
    if (model->link_state == PS_LINK_LIVE)
        return model->link_stale ? PS_UI_TR(stale) : PS_UI_TR(connected_live);
    if (model->link_state == PS_LINK_STALE || model->link_stale)
        return PS_UI_TR(stale);
    if (model->link_state == PS_LINK_CONNECTING)
        return PS_UI_TR(connecting);
    return PS_UI_TR(offline_disconnected);
}

static void reconnect_pressed(lv_event_t *e) {
    (void)e;
    bool ok = ps_sys_request_action(PS_UI_ACTION_RECONNECT, 0);
    ps_ui_toast_show(ok ? PS_UI_TR(event_reconnect_requested) : PS_UI_TR(reconnect_unavailable),
                     2400, !ok);
    ps_sys_refresh_async();
}

static void firmware_confirm(void *user_data) {
    (void)user_data;
    ps_command_intent intent = ps_intent_firmware_restart();
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
    ps_sys_refresh_async();
}

static void firmware_pressed(lv_event_t *e) {
    (void)e;
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(firmware_recovery_confirm),
                            PS_UI_TR(firmware_recovery_body), PS_UI_TR(confirm), PS_UI_TR(cancel),
                            firmware_confirm, NULL);
}

static void auto_reconnect_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    int32_t value = index ? 1 : 0;
    if (!ps_policy_setting_key_allowed("connection.auto_reconnect"))
        return;
    ps_ui_notify_setting(PS_UI_SETTING_AUTO_RECONNECT, value);
    ps_ui_events_record(PS_UI_TR(event_auto_reconnect_title),
                        value ? PS_UI_TR(enabled_label) : PS_UI_TR(disabled_label));
    ps_sys_refresh_async();
}

static uint32_t retry_index(int32_t seconds) {
    for (uint32_t i = 0; i < 4; i++) {
        if (s_retry_values[i] == seconds)
            return i;
    }
    return 1;
}

static void retry_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (!ps_policy_setting_key_allowed("connection.network_timeout"))
        return;
    if (index < 0 || index > 3)
        index = 1;
    int32_t value = s_retry_values[index];
    char detail[24];
    snprintf(detail, sizeof(detail), PS_UI_TR(retry_delay_detail_format), (int)value);
    ps_ui_notify_setting(PS_UI_SETTING_RETRY_DELAY, value);
    ps_ui_events_record(PS_UI_TR(event_retry_delay_title), detail);
    ps_sys_refresh_async();
}

static void format_age(int64_t at_ms, char *out, size_t cap) {
    int64_t now = ps_now_ms();
    if (at_ms <= 0 || now < at_ms) {
        snprintf(out, cap, "%s", PS_UI_TR(time_just_now));
        return;
    }
    int64_t seconds = (now - at_ms) / 1000;
    if (seconds < 60)
        snprintf(out, cap, PS_UI_TR(time_seconds_ago), (long long)seconds);
    else if (seconds < 3600)
        snprintf(out, cap, PS_UI_TR(time_minutes_ago), (long long)(seconds / 60));
    else
        snprintf(out, cap, PS_UI_TR(time_hours_ago), (long long)(seconds / 3600));
}

static void add_event_row(lv_obj_t *parent, const ps_ui_event *event) {
    lv_obj_t *row = ps_sys_tile(parent, PS_UI_M3_ROLE_SURFACE_LOW);
    lv_obj_t *title =
        ps_ui_label(row, event->title[0] ? event->title : PS_UI_TR(alerts_event_fallback),
                    PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    ps_ui_fit(title);
    if (event->detail[0]) {
        lv_obj_t *detail = ps_ui_caption(row, event->detail, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(detail, LV_PCT(100));
        lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
        ps_ui_text_font(detail, &lv_font_montserrat_10);
    }
    char age[24];
    char meta[64];
    format_age(event->at_ms, age, sizeof(age));
    snprintf(meta, sizeof(meta), "%s • %s", age,
             event->acknowledged ? PS_UI_TR(status_acknowledged) : PS_UI_TR(status_new));
    lv_obj_t *label = ps_ui_caption(row, meta, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, &lv_font_montserrat_10);
}

static void ack_all_pressed(lv_event_t *e) {
    (void)e;
    ps_ui_notify_setting(PS_UI_SETTING_ACK_EVENTS, 1);
    ps_sys_refresh_async();
}

static void connection_card(lv_obj_t *body, const ps_ui_model *model) {
    ps_card_parts card = ps_sys_card(body);
    add_heading(card.body, PS_UI_TR(connection_heading));
    ps_sys_info(card.body, PS_UI_TR(status_label), link_status_text(model));
    char host[96];
    if (model->snap.printer.host[0])
        snprintf(host, sizeof(host), "%s:%u", model->snap.printer.host,
                 (unsigned)model->snap.printer.port);
    else
        snprintf(host, sizeof(host), "%s", PS_UI_TR(not_configured));
    ps_sys_info(card.body, PS_UI_TR(printer), host);
    ps_sys_note(card.body, PS_UI_TR(recovery_offline_note));
    ps_sys_action(card.body, PS_UI_TR(reconnect), reconnect_pressed, NULL, PS_UI_M3_BUTTON_TONAL);
    ps_sys_action(card.body, PS_UI_TR(firmware_recovery_action), firmware_pressed, NULL,
                  PS_UI_M3_BUTTON_OUTLINED);
    ps_sys_note(card.body, PS_UI_TR(firmware_recovery_note));
}

static void reconnect_card(lv_obj_t *body, const ps_ui_model *model) {
    ps_card_parts card = ps_sys_card(body);
    add_heading(card.body, PS_UI_TR(auto_reconnect_heading));
    ps_sys_note(card.body, PS_UI_TR(auto_reconnect_note));
    if (ps_policy_setting_key_allowed("connection.auto_reconnect")) {
        const char *modes[] = {PS_UI_TR(off), PS_UI_TR(on)};
        lv_obj_t *toggle = ps_ui_segment(card.body, modes, 2, model->auto_reconnect ? 1u : 0u,
                                         auto_reconnect_selected);
        lv_obj_set_width(toggle, LV_PCT(100));
    }
    if (ps_policy_setting_key_allowed("connection.network_timeout")) {
        uint32_t active = retry_index(model->network_timeout);
        lv_obj_t *delay = ps_ui_segment(card.body, s_retry_labels, 4, active, retry_selected);
        lv_obj_set_width(delay, LV_PCT(100));
        ps_sys_note(card.body, PS_UI_TR(retry_delay_note));
    } else if (!ps_policy_setting_key_allowed("connection.auto_reconnect")) {
        ps_sys_note(card.body, PS_UI_TR(recovery_locked_note));
    }
}

static void events_card(lv_obj_t *body) {
    ps_card_parts card = ps_sys_card(body);
    add_heading(card.body, PS_UI_TR(event_history_heading));
    ps_sys_note(card.body, PS_UI_TR(event_history_note));
    ps_sys_action(card.body, PS_UI_TR(acknowledge_all), ack_all_pressed, NULL,
                  PS_UI_M3_BUTTON_TONAL);
    size_t count = ps_ui_events_snapshot(s_snapshot, PS_UI_EVENTS_MAX);
    if (count == 0) {
        ps_sys_note(card.body, PS_UI_TR(no_events_yet));
        return;
    }
    for (size_t i = 0; i < count; i++)
        add_event_row(card.body, &s_snapshot[i]);
}

void ps_system_build_recovery_page(lv_obj_t *body, const ps_ui_ctx *ctx) {
    if (!body || !ctx || !ctx->model)
        return;
    connection_card(body, ctx->model);
    reconnect_card(body, ctx->model);
    events_card(body);
    s_registering_observers = true;
    (void)lv_subject_add_observer_obj(ps_subj_link, recovery_subject_changed, body, NULL);
    (void)lv_subject_add_observer_obj(ps_subj_stale, recovery_subject_changed, body, NULL);
    (void)lv_subject_add_observer_obj(ps_subj_state, recovery_subject_changed, body, NULL);
    (void)lv_subject_add_observer_obj(ps_subj_alert_count, recovery_subject_changed, body, NULL);
    s_registering_observers = false;
}
