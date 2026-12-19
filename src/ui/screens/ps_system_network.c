/*
 * Purpose: System Wi-Fi page: live link status, AP scan/connect, and IP/DNS config editing.
 * Ownership: Appends LVGL content to caller's body; scan/config state is module-static.
 * Threading: Single UI thread; bounded wpa_cli/ip calls run only on explicit taps/rebuilds.
 * Lifetime: Widgets are LVGL-owned; fixed static buffers hold scan/config state.
 * Related: platform/ps_net_wifi.h, ui/screens/ps_system_pages.h, ps_text_keyboard.h
 */
#include "ui/screens/ps_system_pages.h"

#include <stdio.h>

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

#define NET_AP_MAX 12

static ps_wifi_ap s_aps[NET_AP_MAX];
static ps_wifi_state s_live;
static int s_ap_count;
static bool s_scanned, s_status_loaded;
static char s_connect_ssid[65];
static lv_obj_t *s_connect_dialog, *s_pass_input;

static void copy_text(char *dst, size_t cap, const char *src) {
    snprintf(dst, cap, "%s", src ? src : "");
}
static void refresh_pressed(lv_event_t *e) {
    (void)e;
    ps_wifi_status_refresh();
    ps_sys_refresh_async();
}
static void scan_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_network_edit())
        return;
    s_ap_count = ps_wifi_scan(s_aps, NET_AP_MAX);
    s_scanned = true;
    ps_wifi_status_refresh();
    if (s_ap_count < 0) {
        ps_ui_toast_show("Wi-Fi scan failed or unavailable", 2200, true);
    } else if (s_ap_count == 0) {
        ps_ui_toast_show("No Wi-Fi networks found", 2200, false);
    }
    ps_sys_refresh_async();
}
static void disconnect_pressed(lv_event_t *e) {
    (void)e;
    char notice[120];
    if (!ps_policy_allow_network_edit())
        return;
    bool ok = ps_wifi_disconnect(notice, sizeof(notice));
    ps_wifi_status_refresh();
    ps_ui_toast_show(notice[0] ? notice : (ok ? "Wi-Fi disconnected" : "Disconnect failed"), 2200,
                     !ok);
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
    char notice[120];
    bool ok = ps_wifi_connect(s_connect_ssid, pass, notice, sizeof(notice));
    ps_wifi_status_refresh();
    ps_ui_toast_show(notice[0] ? notice : (ok ? "Wi-Fi connecting" : "Wi-Fi connect failed"), 2200,
                     !ok);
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
    if (!ps_policy_allow_network_edit() || index < 0 || index >= s_ap_count || s_connect_dialog)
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
}

static void build_status(lv_obj_t *parent) {
    ps_wifi_status_read(&s_live);
    ps_card_parts card = ps_sys_card(parent);
    bool available = s_live.status != PS_WIFI_UNAVAILABLE;
    lv_obj_t *head = network_row(card.body);
    lv_obj_t *title = ps_sys_heading(head, "Network status");
    lv_obj_set_flex_grow(title, 1);
    const char *link = !available ? "Wi-Fi unavailable"
                                  : (s_live.connected ? "Wi-Fi connected" : "Wi-Fi disconnected");
    ps_ui_chip(head, link, s_live.connected ? M3E_ROLE_SUCCESS : M3E_ROLE_SURFACE_HIGH,
               s_live.connected ? M3E_ROLE_ON_SUCCESS : M3E_ROLE_ON_SURFACE_VARIANT);
    network_action(head, "Refresh", refresh_pressed, NULL, M3E_BUTTON_TONAL);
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
    if (!parent || !ctx)
        return;
    if (!s_status_loaded) {
        ps_wifi_status_refresh();
        s_status_loaded = true;
    }
    build_status(parent);
    build_access_points(parent);
    ps_system_network_build_config(parent, &s_live);
}
