/*
 * Purpose: System Wi-Fi page: live link status, AP scan/connect, and IP/DNS config editing.
 * Ownership: Appends LVGL content to caller's body; scan/config state is module-static.
 * Threading: Single UI thread; platform worker performs network commands.
 * Lifetime: Widgets are LVGL-owned; fixed static buffers hold scan/config state.
 * Related: platform/ps_net_wifi.h, ui/screens/ps_system_pages.h, ps_text_keyboard.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "platform/ps_net_wifi.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_network_config.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_text_keyboard.h"

#define NET_AP_MAX PS_WIFI_JOB_AP_MAX

static ps_wifi_ap s_aps[NET_AP_MAX];
static ps_wifi_state s_live;
static int s_ap_count;
static bool s_scanned, s_status_loaded;
static ps_printer_id s_status_printer;
static char s_connect_ssid[65];
static lv_obj_t *s_connect_dialog, *s_pass_input;
static lv_timer_t *s_job_timer;
static bool s_refresh_pending, s_discard_job;

static void copy_text(char *dst, size_t cap, const char *src) {
    snprintf(dst, cap, "%s", src ? src : "");
}
static bool network_page_visible(void) {
    const ps_ui_model *model = ps_ui_model_get();
    return model != NULL && model->active_screen == PS_SCREEN_ID_system &&
           ps_system_section_current() == PS_SYS_NETWORK;
}

static bool start_job(ps_wifi_job_kind kind, const char *ssid, const char *passphrase);

static void job_completed(lv_timer_t *timer) {
    ps_wifi_job_result result;
    if (!ps_wifi_job_poll(&result))
        return;
    ps_ui_timer_delete(timer);
    s_job_timer = NULL;
    bool discarded = s_discard_job;
    s_discard_job = false;
    if (!discarded && result.kind == PS_WIFI_JOB_SCAN) {
        s_scanned = true;
        s_ap_count = result.ap_count;
        memcpy(s_aps, result.aps, sizeof(s_aps));
    }
    if (!discarded && network_page_visible() && result.kind != PS_WIFI_JOB_REFRESH) {
        const char *text = result.notice;
        if (!text[0])
            text = result.ok ? "Network operation completed" : "Network operation failed";
        ps_ui_toast_show(text, 2200, !result.ok);
    }
    if (s_refresh_pending) {
        s_refresh_pending = false;
        (void)start_job(PS_WIFI_JOB_REFRESH, NULL, NULL);
    }
    if (network_page_visible())
        ps_ui_refresh_screen();
}

static bool start_job(ps_wifi_job_kind kind, const char *ssid, const char *passphrase) {
    if (s_job_timer)
        return false;
    lv_timer_t *timer = ps_ui_timer_create(job_completed, 100, NULL);
    if (!timer)
        return false;
    if (s_discard_job && ps_wifi_job_busy() && kind == PS_WIFI_JOB_REFRESH) {
        /* Reattach the timer after UI reset. The worker refreshes status on completion. */
        s_job_timer = timer;
        return true;
    }
    if (!ps_wifi_job_start(kind, ssid, passphrase)) {
        ps_ui_timer_delete(timer);
        return false;
    }
    s_discard_job = false;
    s_job_timer = timer;
    return true;
}

void ps_system_network_reset(void) {
    if (s_job_timer) {
        ps_ui_timer_delete(s_job_timer);
        s_job_timer = NULL;
    }
    s_discard_job = ps_wifi_job_busy();
    s_status_loaded = s_scanned = s_refresh_pending = false;
    s_ap_count = 0;
}

void ps_system_network_refresh(void) {
    if (s_job_timer)
        s_refresh_pending = true;
    else if (!start_job(PS_WIFI_JOB_REFRESH, NULL, NULL))
        ps_ui_toast_show("Could not check network status", 2200, true);
}

static void refresh_pressed(lv_event_t *e) {
    (void)e;
    ps_system_network_refresh();
    ps_sys_refresh_async();
}
static void scan_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_network_edit())
        return;
    if (!start_job(PS_WIFI_JOB_SCAN, NULL, NULL))
        ps_ui_toast_show("Could not start Wi-Fi scan", 2200, true);
    ps_sys_refresh_async();
}
static void disconnect_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_network_edit())
        return;
    if (!start_job(PS_WIFI_JOB_DISCONNECT, NULL, NULL))
        ps_ui_toast_show("Could not start Wi-Fi disconnect", 2200, true);
    ps_sys_refresh_async();
}
static void modal_close_cb(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}
static void connect_deleted(lv_event_t *e) {
    (void)e;
    s_connect_dialog = s_pass_input = NULL;
}
static void connect_confirm(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    const char *pass = s_pass_input ? lv_textarea_get_text(s_pass_input) : "";
    if (!ps_policy_allow_network_edit() || !start_job(PS_WIFI_JOB_CONNECT, s_connect_ssid, pass)) {
        ps_ui_toast_show("Could not start Wi-Fi connection", 2200, true);
        return;
    }
    m3e_modal_close(dialog);
    ps_sys_refresh_async();
}
static lv_obj_t *new_textarea(lv_obj_t *parent, const char *text, const char *placeholder) {
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_placeholder_text(ta, placeholder ? placeholder : "");
    lv_textarea_set_text(ta, text ? text : "");
    lv_obj_set_width(ta, LV_PCT(100));
    ps_ui_input_style(ta);
    return ta;
}
static void connect_pressed(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (!ps_policy_allow_network_edit() || index < 0 || index >= s_ap_count || s_connect_dialog ||
        s_job_timer)
        return;
    copy_text(s_connect_ssid, sizeof(s_connect_ssid), s_aps[index].ssid);
    lv_obj_t *dialog = ps_modal_open(ps_ui_layer(), "Connect Wi-Fi");
    if (!dialog)
        return;
    s_connect_dialog = dialog;
    lv_obj_add_event_cb(dialog, connect_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = m3e_modal_body(dialog);
    (void)ps_ui_label(body, s_connect_ssid, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    s_pass_input = new_textarea(body, "", "Wi-Fi password");
    lv_textarea_set_password_mode(s_pass_input, true);
    lv_textarea_set_max_length(s_pass_input, 64);
    ps_text_keyboard(body, s_pass_input);
    lv_obj_t *cancel = ps_modal_footer_button(dialog, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *connect = ps_modal_footer_button(dialog, "Connect", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, modal_close_cb, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(connect, connect_confirm, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}
static lv_obj_t *network_row(lv_obj_t *parent) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, m3e_space(2));
    return row;
}

static void network_action(lv_obj_t *row, const char *label, lv_event_cb_t cb, void *data,
                           m3e_button_variant_t variant) {
    lv_obj_t *action = m3e_button_create(row, label, variant);
    ps_ui_dense(action);
    lv_obj_set_size(action, LV_SIZE_CONTENT, m3e_scale_px(34));
    lv_obj_set_ext_click_area(action, m3e_scale_px(7));
    lv_obj_add_event_cb(action, cb, LV_EVENT_CLICKED, data);
    if (s_job_timer)
        lv_obj_add_state(action, LV_STATE_DISABLED);
}

static void build_status(lv_obj_t *parent) {
    ps_wifi_status_read(&s_live);
    ps_card_parts card = ps_sys_card(parent);
    bool available = s_live.status != PS_WIFI_UNAVAILABLE;
    lv_obj_t *head = network_row(card.body);
    lv_obj_t *title = ps_sys_heading(head, "Network status");
    lv_obj_set_flex_grow(title, 1);
    const char *link = !available ? (s_live.ip[0] ? "LAN connected" : "Wi-Fi unavailable")
                                  : (s_live.connected ? "Wi-Fi connected" : "Wi-Fi disconnected");
    bool connected = available ? s_live.connected : s_live.ip[0] != '\0';
    ps_ui_chip(head, link, connected ? M3E_ROLE_SUCCESS : M3E_ROLE_SURFACE_HIGH,
               connected ? M3E_ROLE_ON_SUCCESS : M3E_ROLE_ON_SURFACE_VARIANT);
    network_action(head, "Refresh", refresh_pressed, NULL, M3E_BUTTON_TONAL);
    if (s_job_timer)
        ps_sys_note(card.body, "Working on network request...");
    if ((available || s_live.ip[0]) && s_live.iface[0])
        ps_sys_info(card.body, "Interface", s_live.iface);
    if (s_live.ssid[0])
        ps_sys_info(card.body, "SSID", s_live.ssid);
    if (s_live.ip[0])
        ps_sys_info(card.body, "IP address", s_live.ip);
    if (s_live.gateway[0])
        ps_sys_info(card.body, "Gateway", s_live.gateway);
    if (!available)
        ps_sys_note(card.body, "Wi-Fi controls require a wireless interface and Wi-Fi backend.");
    if (!ps_policy_allow_network_edit())
        ps_sys_note(card.body, "Network editing is disabled by OEM policy.");
    if (!available || !ps_policy_allow_network_edit())
        return;
    lv_obj_t *actions = network_row(card.body);
    network_action(actions, "Scan Wi-Fi", scan_pressed, NULL, M3E_BUTTON_TONAL);
    if (s_live.connected)
        network_action(actions, "Disconnect", disconnect_pressed, NULL, M3E_BUTTON_OUTLINED);
}

static void build_access_points(lv_obj_t *parent) {
    if (!s_scanned || s_live.status == PS_WIFI_UNAVAILABLE || !ps_policy_allow_network_edit())
        return;
    ps_card_parts card = ps_sys_card(parent);
    ps_sys_heading(card.body, "Nearby Wi-Fi networks");
    if (s_ap_count <= 0) {
        ps_sys_note(card.body, s_ap_count < 0 ? "Wi-Fi scan failed." : "No Wi-Fi networks found.");
        return;
    }
    for (int i = 0; i < s_ap_count && i < NET_AP_MAX; i++) {
        lv_obj_t *row = network_row(card.body);
        lv_obj_t *info = ps_ui_col(row);
        lv_obj_set_flex_grow(info, 2);
        ps_ui_pad(info, 0, 0, 0);
        lv_obj_t *name = ps_ui_label(info, s_aps[i].ssid, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
        ps_ui_fit(name);
        char text[80];
        snprintf(text, sizeof(text), "%s%u%% signal • %s", s_aps[i].connected ? "Connected • " : "",
                 (unsigned)s_aps[i].signal_pct, s_aps[i].security[0] ? s_aps[i].security : "Open");
        ps_ui_fit(ps_ui_caption(info, text, M3E_ROLE_ON_SURFACE_VARIANT));
        network_action(row, s_aps[i].connected ? "Reconnect" : "Connect", connect_pressed,
                       (void *)(intptr_t)i, M3E_BUTTON_FILLED);
    }
}
void ps_system_build_network_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!parent || !ctx || !ctx->model)
        return;
    const ps_printer_id *printer = &ctx->model->snap.printer;
    if (!s_status_loaded || strcmp(s_status_printer.host, printer->host) != 0 ||
        s_status_printer.port != printer->port) {
        ps_system_network_refresh();
        s_status_loaded = true;
        s_status_printer = *printer;
    }
    build_status(parent);
    build_access_points(parent);
    ps_system_network_build_config(parent, &s_live);
}
