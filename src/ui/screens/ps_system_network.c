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
static void build_status(lv_obj_t *parent) {
    ps_wifi_status_read(&s_live);
    ps_card_parts card = ps_sys_card(parent);
    const char *link = s_live.status == PS_WIFI_UNAVAILABLE
                           ? "Unavailable"
                           : (s_live.connected ? "Connected" : "Disconnected");
    ps_sys_info(card.body, "Interface", s_live.iface[0] ? s_live.iface : "wlan0");
    ps_sys_info(card.body, "Wi-Fi", link);
    ps_sys_info(card.body, "SSID", s_live.ssid[0] ? s_live.ssid : "-");
    ps_sys_info(card.body, "IP address", s_live.ip[0] ? s_live.ip : "-");
    ps_sys_info(card.body, "Gateway", s_live.gateway[0] ? s_live.gateway : "-");
    if (s_live.notice[0])
        ps_sys_note(card.body, s_live.notice);
    lv_obj_t *ref = ps_sys_action(card.body, "Refresh", refresh_pressed, NULL, M3E_BUTTON_TEXT);
    lv_obj_set_ext_click_area(ref, 7);
    if (!ps_policy_allow_network_edit()) {
        ps_sys_note(card.body, "Network editing is disabled by OEM policy.");
        return;
    }
    lv_obj_t *scan = ps_sys_action(card.body, "Scan Wi-Fi", scan_pressed, NULL, M3E_BUTTON_TONAL);
    lv_obj_set_ext_click_area(scan, 7);
    if (s_live.connected) {
        lv_obj_t *disc =
            ps_sys_action(card.body, "Disconnect", disconnect_pressed, NULL, M3E_BUTTON_OUTLINED);
        lv_obj_set_ext_click_area(disc, 7);
    }
}
static void build_access_points(lv_obj_t *parent) {
    if (!s_scanned || !ps_policy_allow_network_edit())
        return;
    if (s_ap_count <= 0) {
        ps_card_parts empty = ps_sys_card(parent);
        ps_sys_note(empty.body,
                    s_ap_count < 0 ? "Wi-Fi scan unavailable." : "No Wi-Fi networks found.");
        return;
    }
    for (int i = 0; i < s_ap_count && i < NET_AP_MAX; i++) {
        ps_card_parts card = ps_sys_card(parent);
        lv_obj_t *head = ps_ui_row(card.body);
        lv_obj_set_width(head, LV_PCT(100));
        ps_ui_pad(head, 0, 0, m3e_space(1));
        lv_obj_t *name = ps_ui_label(head, s_aps[i].ssid, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
        lv_obj_set_flex_grow(name, 1);
        if (s_aps[i].connected)
            (void)ps_ui_chip(head, "Connected", M3E_ROLE_PRIMARY_CONTAINER,
                             M3E_ROLE_ON_PRIMARY_CONTAINER);
        char text[80];
        snprintf(text, sizeof(text), "%u%% signal  %s", (unsigned)s_aps[i].signal_pct,
                 s_aps[i].security[0] ? s_aps[i].security : "Open");
        ps_sys_note(card.body, text);
        lv_obj_t *btn = ps_sys_action(card.body, s_aps[i].connected ? "Reconnect" : "Connect",
                                      connect_pressed, (void *)(intptr_t)i, M3E_BUTTON_FILLED);
        lv_obj_set_ext_click_area(btn, 7);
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
