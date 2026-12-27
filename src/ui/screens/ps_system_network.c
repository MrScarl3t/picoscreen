/*
 * Purpose: System Wi-Fi page: live link status, AP scan/connect, and IP/DNS config editing.
 * Ownership: Appends LVGL content to caller's body; scan/config state is module-static.
 * Threading: Single UI thread; platform worker performs network commands.
 * Lifetime: Widgets are LVGL-owned; fixed static buffers hold scan/config state.
 * Related: app/ps_app_wifi.h, ui/screens/ps_system_pages.h, ps_text_keyboard.h
 */
#include "app/ps_app_wifi.h"
#include "config/ps_policy.h"
#include "m3_ime_bridge.h"
#include "m3_tpl_secure_text_field.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_network_config.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_text_keyboard.h"
#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>
#include <string.h>

typedef struct wifi_pass_state {
    m3_tpl_secure_text_field_state_t field;
    m3_ime_bridge_t ime;
    uint64_t ime_session;
    lv_obj_t *mirror;
    bool syncing;
} wifi_pass_state;

#define NET_AP_MAX PS_WIFI_JOB_AP_MAX
static ps_wifi_ap s_aps[NET_AP_MAX];
static ps_wifi_state s_live;
static int s_ap_count;
static bool s_status_loaded;
static ps_printer_id s_status_printer;
static char s_connect_ssid[65];
static lv_obj_t *s_connect_dialog, *s_pass_input;
static lv_obj_t *s_scan_dialog;
static lv_timer_t *s_job_timer;
static bool s_refresh_pending, s_discard_job;
static bool s_config_expanded;
static lv_obj_t *network_row(lv_obj_t *parent);
static void scan_open(lv_event_t *e);
static void network_action(lv_obj_t *row, const char *label, lv_event_cb_t cb, void *data,
                           ps_ui_m3_button_variant_t variant);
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
        s_ap_count = result.ap_count;
        memcpy(s_aps, result.aps, sizeof(s_aps));
        if (s_scan_dialog && network_page_visible()) {
            ps_ui_m3_modal_close(s_scan_dialog);
            scan_open(NULL);
        }
    }
    if (!discarded && network_page_visible() && result.notice[0] &&
        (result.kind == PS_WIFI_JOB_CONNECT || result.kind == PS_WIFI_JOB_DISCONNECT))
        ps_ui_toast_show(result.notice, 2200, !result.ok);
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
    ps_system_network_config_set_refresh(ps_system_network_refresh);
    if (s_job_timer) {
        ps_ui_timer_delete(s_job_timer);
        s_job_timer = NULL;
    }
    s_discard_job = ps_wifi_job_busy();
    s_status_loaded = s_refresh_pending = false;
    s_config_expanded = false;
    s_ap_count = 0;
}

void ps_system_network_refresh(void) {
    if (s_job_timer)
        s_refresh_pending = true;
    else if (!start_job(PS_WIFI_JOB_REFRESH, NULL, NULL))
        ps_ui_toast_show(PS_UI_TR(net_check_failed), 2200, true);
}
static void refresh_pressed(lv_event_t *e) {
    (void)e;
    if (s_job_timer)
        return;
    ps_system_network_refresh();
    ps_sys_refresh_async();
}
static void scan_pressed(lv_event_t *e) {
    if (!ps_policy_allow_network_edit() || s_job_timer)
        return;
    ps_ui_m3_modal_close(s_scan_dialog);
    scan_open(e);
}
static void disconnect_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_network_edit())
        return;
    if (!start_job(PS_WIFI_JOB_DISCONNECT, NULL, NULL))
        ps_ui_toast_show(PS_UI_TR(net_disconnect_failed), 2200, true);
    ps_sys_refresh_async();
}
static void pass_sync_mirror(wifi_pass_state *st) {
    if (!st || st->syncing || !st->mirror)
        return;
    st->syncing = true;
    lv_textarea_set_text(st->mirror, st->field.text);
    st->syncing = false;
}
static bool pass_ime_commit(void *user, const char *text) {
    wifi_pass_state *st = user;
    return st && st->field.root && m3_tpl_secure_text_field_insert(&st->field, text);
}
static size_t pass_codepoints(const char *text, size_t bytes) {
    size_t count = 0;
    for (size_t i = 0; i < bytes; i++) {
        if (((unsigned char)text[i] & 0xC0u) != 0x80u)
            count++;
    }
    return count;
}
static void pass_mirror_changed(lv_event_t *e) {
    wifi_pass_state *st = lv_event_get_user_data(e);
    if (!st || st->syncing || !st->field.root)
        return;
    const char *next = lv_textarea_get_text(st->mirror);
    if (!next)
        next = "";
    size_t next_len = strlen(next);
    size_t common = 0;
    while (common < st->field.length && common < next_len && st->field.text[common] == next[common])
        common++;
    while (common > 0 && ((unsigned char)next[common] & 0xC0u) == 0x80u)
        common--;
    st->syncing = true;
    size_t keep_cp = pass_codepoints(st->field.text, common);
    size_t cur_cp = pass_codepoints(st->field.text, st->field.length);
    m3_tpl_secure_text_field_set_caret(&st->field, cur_cp);
    while (cur_cp > keep_cp) {
        if (!m3_tpl_secure_text_field_backspace(&st->field))
            break;
        cur_cp--;
    }
    if (next[common]) {
        if (st->ime_session)
            (void)m3_ime_bridge_commit(&st->ime, st->ime_session, next + common);
        else
            (void)m3_tpl_secure_text_field_insert(&st->field, next + common);
    }
    st->syncing = false;
}
static void pass_field_event(lv_event_t *e) {
    wifi_pass_state *st = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (!st)
        return;
    if (code == LV_EVENT_FOCUSED) {
        if (!st->ime_session && st->field.root)
            st->ime_session = m3_ime_bridge_open(&st->ime, st->field.root, pass_ime_commit, st);
    } else if (code == LV_EVENT_DEFOCUSED) {
        m3_ime_bridge_close(&st->ime);
        st->ime_session = 0;
    } else if (code == LV_EVENT_KEY) {
        pass_sync_mirror(st);
    } else if (code == LV_EVENT_DELETE) {
        m3_ime_bridge_close(&st->ime);
        st->ime_session = 0;
        if (st->mirror) {
            lv_obj_remove_event_cb_with_user_data(st->mirror, pass_mirror_changed, st);
            st->mirror = NULL;
        }
        lv_free(st);
    }
}
static void connect_deleted(lv_event_t *e) {
    (void)e;
    s_connect_dialog = s_pass_input = NULL;
}
static void connect_confirm(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    const char *pass = s_pass_input ? lv_textarea_get_text(s_pass_input) : "";
    if (!ps_policy_allow_network_edit() || !start_job(PS_WIFI_JOB_CONNECT, s_connect_ssid, pass)) {
        ps_ui_toast_show(PS_UI_TR(net_connect_failed), 2200, true);
        return;
    }
    ps_ui_m3_modal_close(dialog);
    ps_sys_refresh_async();
}
static void connect_pressed(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (!ps_policy_allow_network_edit() || index < 0 || index >= s_ap_count || s_connect_dialog ||
        s_job_timer)
        return;
    snprintf(s_connect_ssid, sizeof(s_connect_ssid), "%s", s_aps[index].ssid);
    lv_obj_t *dialog = ps_modal_open(ps_ui_layer(), PS_UI_TR(connect_wifi_title));
    if (!dialog)
        return;
    s_connect_dialog = dialog;
    lv_obj_add_event_cb(dialog, connect_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    (void)ps_ui_label(body, s_connect_ssid, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    if (strcmp(s_aps[index].security, "Open") != 0) {
        s_pass_input = lv_textarea_create(body);
        lv_textarea_set_one_line(s_pass_input, true);
        lv_textarea_set_placeholder_text(s_pass_input, PS_UI_TR(wifi_password));
        lv_textarea_set_password_mode(s_pass_input, true);
        lv_textarea_set_max_length(s_pass_input, 64);
        wifi_pass_state *st = lv_malloc_zeroed(sizeof(*st));
        if (st) {
            const m3_tpl_secure_text_field_cfg_t cfg = {.label = PS_UI_TR(wifi_password)};
            lv_obj_t *root =
                m3_tpl_secure_text_field_create(body, ps_ui_m3_context(), &st->field, &cfg);
            if (!root || !lv_obj_add_event_cb(root, pass_field_event, LV_EVENT_ALL, st)) {
                m3_tpl_secure_text_field_destroy(&st->field);
                lv_free(st);
                lv_obj_set_width(s_pass_input, LV_PCT(100));
                ps_ui_input_style(s_pass_input);
            } else {
                st->mirror = s_pass_input;
                lv_obj_set_hidden(s_pass_input, true);
                lv_obj_add_event_cb(s_pass_input, pass_mirror_changed, LV_EVENT_VALUE_CHANGED, st);
            }
        } else {
            lv_obj_set_width(s_pass_input, LV_PCT(100));
            ps_ui_input_style(s_pass_input);
        }
        ps_text_keyboard(body, s_pass_input);
    }
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *connect = ps_modal_footer_button(dialog, PS_UI_TR(connect), PS_UI_M3_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, ps_modal_close_cb, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(connect, connect_confirm, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}
static void scan_deleted(lv_event_t *e) {
    (void)e;
    s_scan_dialog = NULL;
}
static void expand_config(lv_event_t *e) {
    (void)e;
    s_config_expanded = !s_config_expanded;
    ps_ui_refresh_screen();
}
static void scan_open(lv_event_t *e) {
    if (s_scan_dialog || !ps_policy_allow_network_edit() || (e && s_job_timer))
        return;
    s_scan_dialog = ps_modal_open(ps_ui_layer(), PS_UI_TR(connect_change_wifi));
    if (!s_scan_dialog)
        return;
    lv_obj_add_event_cb(s_scan_dialog, scan_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(s_scan_dialog);
    if (e && !start_job(PS_WIFI_JOB_SCAN, NULL, NULL))
        s_ap_count = -1;
    if (s_job_timer)
        ps_sys_note(body, PS_UI_TR(scanning_wifi_networks));
    else if (s_ap_count <= 0)
        ps_sys_note(body, s_ap_count < 0 ? PS_UI_TR(wifi_scan_failed) : PS_UI_TR(no_wifi_networks));
    for (int i = 0; !s_job_timer && i < s_ap_count && i < NET_AP_MAX; i++) {
        lv_obj_t *row = network_row(body);
        if (strcmp(s_aps[i].security, "Open") != 0)
            ps_ui_m3_icon_create(row, PS_UI_M3_ICON_LOCK, ps_ui_m3_scale_px(20),
                                 PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_t *info = ps_ui_col(row);
        lv_obj_set_flex_grow(info, 1);
        ps_ui_fit(ps_ui_label(info, s_aps[i].ssid, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE));
        char text[48];
        snprintf(text, sizeof(text), "%s %u%% %s", LV_SYMBOL_WIFI, (unsigned)s_aps[i].signal_pct,
                 s_aps[i].connected ? PS_UI_TR(connected) : "");
        ps_ui_fit(ps_ui_caption(info, text, PS_UI_M3_ROLE_ON_SURFACE_VARIANT));
        network_action(row, s_aps[i].connected ? PS_UI_TR(reconnect) : PS_UI_TR(connect),
                       connect_pressed, (void *)(intptr_t)i, PS_UI_M3_BUTTON_FILLED);
    }
    network_action(ps_ui_m3_modal_footer(s_scan_dialog), PS_UI_TR(scan_wifi), scan_pressed, NULL,
                   PS_UI_M3_BUTTON_TONAL);
    ps_modal_finish(s_scan_dialog);
    ps_sys_refresh_async();
}
static lv_obj_t *network_row(lv_obj_t *parent) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(2));
    return row;
}
static void network_action(lv_obj_t *row, const char *label, lv_event_cb_t cb, void *data,
                           ps_ui_m3_button_variant_t variant) {
    lv_obj_t *action = ps_ui_action_button(row, label, variant, s_job_timer != NULL, cb, data);
    ps_ui_dense(action);
    lv_obj_set_size(action, LV_SIZE_CONTENT, ps_ui_m3_scale_px(34));
    lv_obj_set_ext_click_area(action, ps_ui_m3_scale_px(7));
}
static lv_obj_t *build_status(lv_obj_t *parent, const ps_ui_model *model) {
    ps_wifi_status_read(&s_live);
    bool lan_active = model->mock_host_metrics || s_live.lan_connected || s_live.lan_ip[0];
    if (lan_active) {
        ps_card_parts lan = ps_sys_card(parent);
        ps_ui_chip(lan.body, PS_UI_TR(lan_connected), PS_UI_M3_ROLE_SECONDARY_CONTAINER,
                   PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
        ps_sys_info(lan.body, PS_UI_TR(adapter_label),
                    model->mock_host_metrics
                        ? (model->mock_usb_lan ? PS_UI_TR(usb_lan) : PS_UI_TR(native_lan))
                        : (s_live.lan_adapter[0] ? s_live.lan_adapter : "--"));
        ps_sys_info(lan.body, PS_UI_TR(iface_label),
                    model->mock_host_metrics ? "eth0"
                                             : (s_live.lan_iface[0] ? s_live.lan_iface : "--"));
        ps_sys_info(lan.body, PS_UI_TR(ip_address),
                    model->mock_host_metrics ? "192.0.2.20"
                                             : (s_live.lan_ip[0] ? s_live.lan_ip : "--"));
    }
    ps_card_parts card = ps_sys_card(parent);
    bool available = s_live.status != PS_WIFI_UNAVAILABLE;
    lv_obj_t *head = network_row(card.body);
    lv_obj_t *title = ps_sys_heading(head, PS_UI_TR(current_connection));
    lv_obj_set_flex_grow(title, 1);
    const char *link =
        !available ? PS_UI_TR(wifi_unavailable)
                   : (s_live.connected ? PS_UI_TR(wifi_connected) : PS_UI_TR(wifi_disconnected));
    bool connected = available ? s_live.connected : s_live.ip[0] != '\0';
    ps_ui_chip(head, link,
               connected ? PS_UI_M3_ROLE_SECONDARY_CONTAINER : PS_UI_M3_ROLE_SURFACE_HIGH,
               connected ? PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER : PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    if (s_live.ssid[0])
        ps_sys_info(card.body, PS_UI_TR(ssid_label), s_live.ssid);
    if (s_live.ip[0])
        ps_sys_info(card.body, PS_UI_TR(ip_address), s_live.ip);
    if (s_live.gateway[0])
        ps_sys_info(card.body, PS_UI_TR(gateway_label), s_live.gateway);
    if (s_live.dns[0])
        ps_sys_info(card.body, PS_UI_TR(dns), s_live.dns);
    if (s_live.signal_dbm < 0) {
        char signal[32];
        snprintf(signal, sizeof(signal), PS_UI_TR(signal_dbm_format), s_live.signal_dbm);
        ps_sys_info(card.body, PS_UI_TR(signal), signal);
    }
    if ((available || s_live.ip[0]) && s_live.iface[0])
        ps_sys_info(card.body, PS_UI_TR(iface_label), s_live.iface);
    lv_obj_t *actions = network_row(parent);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(actions, 0, ps_ui_m3_space(2), ps_ui_m3_space(2));
    if (available && ps_policy_allow_network_edit()) {
        network_action(actions, PS_UI_TR(connect_change_wifi), scan_open, NULL,
                       PS_UI_M3_BUTTON_FILLED);
        if (s_live.connected)
            network_action(actions, PS_UI_TR(disconnect), disconnect_pressed, NULL,
                           PS_UI_M3_BUTTON_OUTLINED);
    }
    network_action(actions, s_job_timer ? PS_UI_TR(network_checking) : PS_UI_TR(refresh),
                   refresh_pressed, NULL, PS_UI_M3_BUTTON_TONAL);
    return actions;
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
    lv_obj_t *actions = build_status(parent, ctx->model);
    if (!ps_policy_allow_network_edit())
        return;
    network_action(actions, PS_UI_TR(ip_dns_settings), expand_config, NULL, PS_UI_M3_BUTTON_TONAL);
    if (s_config_expanded)
        ps_system_network_build_config(parent, s_live.iface, s_live.ip, s_live.gateway);
}
