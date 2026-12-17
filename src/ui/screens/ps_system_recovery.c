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
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"

static const char *const s_retry_labels[] = {"3s", "5s", "10s", "20s"};
static const int32_t s_retry_values[] = {3, 5, 10, 20};
static ps_ui_event s_snapshot[PS_UI_EVENTS_MAX];

static void add_heading(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_label(body, text, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
}

static const char *link_status_text(const ps_ui_model *model) {
    if (model->link_state == PS_LINK_LIVE)
        return model->link_stale ? "Stale" : "Connected (Live)";
    if (model->link_state == PS_LINK_STALE || model->link_stale)
        return "Stale";
    if (model->link_state == PS_LINK_CONNECTING)
        return "Connecting";
    return "Offline (Disconnected)";
}

static void reconnect_pressed(lv_event_t *e) {
    (void)e;
    bool ok = ps_sys_request_action(PS_UI_ACTION_RECONNECT, 0);
    ps_ui_toast_show(ok ? "Reconnect requested" : "Reconnect unavailable", 2400, !ok);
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
    m3e_confirm_dialog(ps_ui_layer(), "Firmware recovery?",
                       "Recovery restarts printer firmware and reconnects the printer. "
                       "Active prints will stop.",
                       "Confirm", "Cancel", firmware_confirm, NULL);
}

static void auto_reconnect_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    int32_t value = index ? 1 : 0;
    if (!ps_policy_setting_key_allowed("connection.auto_reconnect"))
        return;
    ps_ui_notify_setting(PS_UI_SETTING_AUTO_RECONNECT, value);
    ps_ui_events_record("Auto-reconnect", value ? "Enabled" : "Disabled");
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
    snprintf(detail, sizeof(detail), "%d s", (int)value);
    ps_ui_notify_setting(PS_UI_SETTING_RETRY_DELAY, value);
    ps_ui_events_record("Retry delay", detail);
    ps_sys_refresh_async();
}

static void format_age(int64_t at_ms, char *out, size_t cap) {
    int64_t now = ps_now_ms();
    if (at_ms <= 0 || now < at_ms) {
        snprintf(out, cap, "just now");
        return;
    }
    int64_t seconds = (now - at_ms) / 1000;
    if (seconds < 60)
        snprintf(out, cap, "%llds ago", (long long)seconds);
    else if (seconds < 3600)
        snprintf(out, cap, "%lldm ago", (long long)(seconds / 60));
    else
        snprintf(out, cap, "%lldh ago", (long long)(seconds / 3600));
}

static void add_event_row(lv_obj_t *parent, const ps_ui_event *event) {
    lv_obj_t *row = ps_sys_tile(parent, M3E_ROLE_SURFACE_LOW);
    lv_obj_t *title = ps_ui_label(row, event->title[0] ? event->title : "Event", M3E_TEXT_LABEL,
                                  M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    ps_ui_fit(title);
    if (event->detail[0]) {
        lv_obj_t *detail = ps_ui_caption(row, event->detail, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(detail, LV_PCT(100));
        lv_label_set_long_mode(detail, LV_LABEL_LONG_WRAP);
        ps_ui_text_font(detail, &lv_font_montserrat_10);
    }
    char age[24];
    char meta[64];
    format_age(event->at_ms, age, sizeof(age));
    snprintf(meta, sizeof(meta), "%s • %s", age, event->acknowledged ? "Acknowledged" : "New");
    lv_obj_t *label = ps_ui_caption(row, meta, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, &lv_font_montserrat_10);
}

static void ack_all_pressed(lv_event_t *e) {
    (void)e;
    ps_ui_notify_setting(PS_UI_SETTING_ACK_EVENTS, 1);
    ps_sys_refresh_async();
}

static void connection_card(lv_obj_t *body, const ps_ui_model *model) {
    ps_card_parts card = ps_sys_card(body);
    add_heading(card.body, "Connection");
    ps_sys_info(card.body, "Status", link_status_text(model));
    char host[96];
    if (model->snap.printer.host[0])
        snprintf(host, sizeof(host), "%s:%u", model->snap.printer.host,
                 (unsigned)model->snap.printer.port);
    else
        snprintf(host, sizeof(host), "Not configured");
    ps_sys_info(card.body, "Printer", host);
    ps_sys_note(card.body,
                "Offline readings are stale and safety commands remain blocked until reconnect.");
    ps_sys_action(card.body, "Reconnect", reconnect_pressed, NULL, M3E_BUTTON_TONAL);
    ps_sys_action(card.body, "Firmware Recovery", firmware_pressed, NULL, M3E_BUTTON_OUTLINED);
    ps_sys_note(card.body,
                "Firmware recovery restarts printer firmware and reconnects the printer.");
}

static void reconnect_card(lv_obj_t *body, const ps_ui_model *model) {
    ps_card_parts card = ps_sys_card(body);
    add_heading(card.body, "Automatic reconnect");
    ps_sys_note(card.body,
                "Attempts to restore connection after the configured delay. Never resumes a "
                "failed print.");
    if (ps_policy_setting_key_allowed("connection.auto_reconnect")) {
        static const char *const modes[] = {"Off", "On"};
        lv_obj_t *toggle = ps_ui_segment(card.body, modes, 2, model->auto_reconnect ? 1u : 0u,
                                         auto_reconnect_selected);
        lv_obj_set_width(toggle, LV_PCT(100));
    }
    if (ps_policy_setting_key_allowed("connection.network_timeout")) {
        uint32_t active = retry_index(model->network_timeout);
        lv_obj_t *delay = ps_ui_segment(card.body, s_retry_labels, 4, active, retry_selected);
        lv_obj_set_width(delay, LV_PCT(100));
        ps_sys_note(card.body, "Retry delay between connection attempts (seconds).");
    } else if (!ps_policy_setting_key_allowed("connection.auto_reconnect")) {
        ps_sys_note(card.body, "Connection recovery settings are locked by OEM policy.");
    }
}

static void events_card(lv_obj_t *body) {
    ps_card_parts card = ps_sys_card(body);
    add_heading(card.body, "Event History");
    ps_sys_note(card.body, "Latest 100 events. Acknowledgment does not clear a fault.");
    ps_sys_action(card.body, "Acknowledge all", ack_all_pressed, NULL, M3E_BUTTON_TONAL);
    size_t count = ps_ui_events_snapshot(s_snapshot, PS_UI_EVENTS_MAX);
    if (count == 0) {
        ps_sys_note(card.body, "No events yet.");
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
}
