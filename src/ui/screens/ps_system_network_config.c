/*
 * Purpose: Builds the System Wi-Fi IP/DNS config card with policy-aware fields and modal input.
 * Ownership: Appends LVGL content to caller's parent; config state is module-static.
 * Threading: Single UI thread only; save requests go through ps_ui_request_action.
 * Lifetime: Widgets are LVGL-owned; fixed static buffers, no heap.
 * Related: ui/screens/ps_system_network_config.h, ps_system_network.c, ps_text_keyboard.h
 */
#include "ui/screens/ps_system_network_config.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/ps_policy.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_text_keyboard.h"
#include "ui/widgets/ps_ui_widgets.h"

enum { F_IFACE, F_IP, F_GW, F_DNS1, F_DNS2, NET_FIELDS };

typedef struct {
    char fields[NET_FIELDS][48];
    int32_t ip_mode, dns_mode;
} network_settings;

static void (*s_refresh_network)(void);

static bool s_cfg_loaded;
static network_settings s_saved;
static int32_t s_ip_mode, s_dns_mode;
static int s_kb_index;
static char s_field_data[NET_FIELDS][48];
static lv_obj_t *s_kb_dialog, *s_kb_input;

static const char *const s_field_keys[NET_FIELDS] = {"network.net_iface", "network.net_ip",
                                                     "network.net_gw", "network.net_dns1",
                                                     "network.net_dns2"};
static const ps_tr_key s_field_names[NET_FIELDS] = {
    PS_TR_iface_label, PS_TR_ip_address, PS_TR_gateway_label, PS_TR_dns1_label, PS_TR_dns2_label};
static const ps_tr_key s_field_placeholders[NET_FIELDS] = {
    PS_TR_iface_placeholder, PS_TR_ip_placeholder, PS_TR_gateway_label, PS_TR_dns1_placeholder,
    PS_TR_dns2_placeholder};

static void copy_text(char *dst, size_t cap, const char *src) {
    snprintf(dst, cap, "%s", src ? src : "");
}
static int32_t cfg_mode(const char *key) {
    char text[8] = {0};
    return ps_ui_cfg_get(key, text, sizeof(text)) && atoi(text);
}
void ps_system_network_config_reload(void) {
    s_cfg_loaded = false;
    s_kb_input = NULL;
    if (s_kb_dialog)
        ps_ui_m3_modal_close(s_kb_dialog);
}

static void cfg_load(const ps_wifi_state *live) {
    network_settings saved = {0};
    for (int i = 0; i < NET_FIELDS; i++) {
        if (!ps_ui_cfg_get(s_field_keys[i], saved.fields[i], sizeof(saved.fields[i])))
            saved.fields[i][0] = '\0';
    }
    saved.ip_mode = cfg_mode("network.net_ip_mode");
    saved.dns_mode = cfg_mode("network.net_dns_mode");
    bool changed =
        !s_cfg_loaded || saved.ip_mode != s_saved.ip_mode || saved.dns_mode != s_saved.dns_mode;
    for (int i = 0; i < NET_FIELDS; i++)
        changed |= strcmp(saved.fields[i], s_saved.fields[i]) != 0;
    if (!changed)
        return;

    ps_system_network_config_reload();
    s_cfg_loaded = true;
    s_saved = saved;
    memcpy(s_field_data, saved.fields, sizeof(s_field_data));
    if (!s_field_data[F_IFACE][0])
        copy_text(s_field_data[F_IFACE], sizeof(s_field_data[F_IFACE]),
                  live->iface[0] ? live->iface : "wlan0");
    if (!s_field_data[F_IP][0] && live->ip[0])
        copy_text(s_field_data[F_IP], sizeof(s_field_data[F_IP]), live->ip);
    if (!s_field_data[F_GW][0] && live->gateway[0])
        copy_text(s_field_data[F_GW], sizeof(s_field_data[F_GW]), live->gateway);
    s_ip_mode = saved.ip_mode;
    s_dns_mode = saved.dns_mode;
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
static void ip_sel(lv_event_t *e) {
    if (!ps_policy_allow_network_edit() || !ps_policy_setting_key_allowed("network.net_ip_mode"))
        return;
    s_ip_mode = (int)(intptr_t)lv_event_get_user_data(e) ? 1 : 0;
    ps_sys_refresh_async();
}
static void dns_sel(lv_event_t *e) {
    if (!ps_policy_allow_network_edit() || !ps_policy_setting_key_allowed("network.net_dns_mode"))
        return;
    s_dns_mode = (int)(intptr_t)lv_event_get_user_data(e) ? 1 : 0;
    ps_sys_refresh_async();
}
static void kb_closed(lv_event_t *e) {
    (void)e;
    s_kb_dialog = s_kb_input = NULL;
}
static void kb_done(lv_event_t *e) {
    if (s_kb_input && ps_policy_allow_network_edit() &&
        ps_policy_setting_key_allowed(s_field_keys[s_kb_index])) {
        copy_text(s_field_data[s_kb_index], sizeof(s_field_data[s_kb_index]),
                  lv_textarea_get_text(s_kb_input));
        ps_sys_refresh_async();
    }
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}
static void field_clicked(lv_event_t *e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (!ps_policy_allow_network_edit() || index < 0 || index >= NET_FIELDS || s_kb_dialog)
        return;
    int32_t language = ps_ui_model_get()->language;
    lv_obj_t *dialog = ps_modal_open(ps_ui_layer(), ps_tr(s_field_names[index], language));
    if (!dialog)
        return;
    s_kb_dialog = dialog;
    s_kb_index = index;
    lv_obj_add_event_cb(dialog, kb_closed, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    s_kb_input =
        new_textarea(body, s_field_data[index], ps_tr(s_field_placeholders[index], language));
    lv_textarea_set_max_length(s_kb_input, sizeof(s_field_data[index]) - 1);
    if (ps_text_keyboard(body, s_kb_input) == NULL) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *done = ps_modal_footer_button(dialog, PS_UI_TR(done), PS_UI_M3_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, ps_modal_close_cb, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(done, kb_done, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}
static bool address_valid(const char *text, bool allow_prefix) {
    char host[sizeof(s_field_data[F_IP])];
    unsigned char address[16];
    const char *prefix = strchr(text, '/');
    if (prefix) {
        if (!allow_prefix || prefix == text || prefix[1] == '\0')
            return false;
        size_t length = (size_t)(prefix - text);
        memcpy(host, text, length);
        host[length] = '\0';
        text = host;
    }
    bool ipv4 = inet_pton(AF_INET, text, address) == 1;
    if (!ipv4 && inet_pton(AF_INET6, text, address) != 1)
        return false;
    if (!prefix)
        return true;
    unsigned bits = 0;
    for (++prefix; *prefix; prefix++) {
        if (*prefix < '0' || *prefix > '9')
            return false;
        bits = bits * 10u + (unsigned)(*prefix - '0');
        if (bits > (ipv4 ? 32u : 128u))
            return false;
    }
    return true;
}

static bool editable_address_valid(int field, bool required) {
    const char *text = s_field_data[field];
    return !ps_policy_setting_key_allowed(s_field_keys[field]) ||
           ((!required && !text[0]) || address_valid(text, field == F_IP));
}

static void apply_pressed(lv_event_t *e) {
    (void)e;
    static const char *const keys[] = {
        "network.net_iface",    "network.net_ip_mode", "network.net_ip",  "network.net_gw",
        "network.net_dns_mode", "network.net_dns1",    "network.net_dns2"};
    const char *vals[] = {s_field_data[F_IFACE], s_ip_mode ? "1" : "0",  s_field_data[F_IP],
                          s_field_data[F_GW],    s_dns_mode ? "1" : "0", s_field_data[F_DNS1],
                          s_field_data[F_DNS2]};
    bool ok = true;
    if (!ps_policy_allow_network_edit())
        return;
    if ((s_ip_mode &&
         (!editable_address_valid(F_IP, true) || !editable_address_valid(F_GW, false))) ||
        (s_dns_mode &&
         (!editable_address_valid(F_DNS1, false) || !editable_address_valid(F_DNS2, false)))) {
        ps_ui_toast_show(PS_UI_TR(net_addresses_invalid), 2200, true);
        return;
    }
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if (!ps_policy_setting_key_allowed(keys[i]))
            continue;
        if ((i == 2 || i == 3) && !s_ip_mode)
            continue;
        if ((i == 5 || i == 6) && !s_dns_mode)
            continue;
        if (!ps_ui_cfg_set(keys[i], vals[i]))
            ok = false;
    }
    if (!ps_ui_request_action(PS_UI_ACTION_SAVE_CONFIG, 0))
        ok = false;
    if (ok && s_refresh_network)
        s_refresh_network();
    ps_ui_toast_show(ok ? PS_UI_TR(net_settings_saved) : PS_UI_TR(net_settings_save_failed), 2200,
                     !ok);
    ps_sys_refresh_async();
}
static void enlarge_segment(lv_obj_t *seg) {
    if (!seg)
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(seg); i++) {
        lv_obj_t *chip = lv_obj_get_child(seg, (int32_t)i);
        lv_obj_set_height(chip, ps_ui_m3_scale_px(38));
        lv_obj_set_ext_click_area(chip, ps_ui_m3_scale_px(5));
    }
}
void ps_system_network_config_set_refresh(void (*refresh)(void)) {
    s_refresh_network = refresh;
}

void ps_system_network_build_config(lv_obj_t *parent, const ps_wifi_state *live) {
    bool any_editable = false;
    cfg_load(live);
    if (!ps_policy_allow_network_edit())
        return;
    ps_card_parts card = ps_sys_card(parent);
    const char *const ip_modes[] = {PS_UI_TR(dhcp_label), PS_UI_TR(static_label)};
    const char *const dns_modes[] = {PS_UI_TR(dns_auto), PS_UI_TR(dns_custom)};
    bool edit_ip = ps_policy_setting_key_allowed("network.net_ip_mode");
    bool edit_dns = ps_policy_setting_key_allowed("network.net_dns_mode");
    if (edit_ip || edit_dns) {
        lv_obj_t *modes = ps_ui_row(card.body);
        lv_obj_set_width(modes, LV_PCT(100));
        ps_ui_pad(modes, 0, 0, ps_ui_m3_space(1));
        if (edit_ip)
            ps_ui_segment(modes, ip_modes, 2, (uint32_t)s_ip_mode, ip_sel);
        if (edit_dns)
            ps_ui_segment(modes, dns_modes, 2, (uint32_t)s_dns_mode, dns_sel);
        for (uint32_t i = 0; i < lv_obj_get_child_count(modes); i++) {
            lv_obj_t *seg = lv_obj_get_child(modes, (int32_t)i);
            lv_obj_set_width(seg, 0);
            lv_obj_set_flex_grow(seg, 1);
            enlarge_segment(seg);
        }
        any_editable = true;
    }
    int32_t language = ps_ui_model_get()->language;
    for (int i = 0; i < NET_FIELDS; i++) {
        if ((i == F_IP || i == F_GW) && !s_ip_mode)
            continue;
        if ((i == F_DNS1 || i == F_DNS2) && !s_dns_mode)
            continue;
        if (!ps_policy_setting_key_allowed(s_field_keys[i]))
            continue;
        any_editable = true;
        lv_obj_t *field = ps_ui_row(card.body);
        lv_obj_set_width(field, LV_PCT(100));
        ps_ui_pad(field, 0, 0, ps_ui_m3_space(2));
        lv_obj_t *label = ps_ui_caption(field, ps_tr(s_field_names[i], language),
                                        PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(label, LV_PCT(22));
        ps_ui_single_line(label);
        lv_obj_t *ta =
            new_textarea(field, s_field_data[i], ps_tr(s_field_placeholders[i], language));
        lv_obj_set_width(ta, 0);
        lv_obj_set_flex_grow(ta, 1);
        lv_obj_set_height(ta, ps_ui_m3_scale_px(40));
        lv_obj_set_ext_click_area(ta, ps_ui_m3_scale_px(4));
        lv_obj_set_scrollbar_mode(ta, LV_SCROLLBAR_MODE_OFF);
        ps_ui_text_font(ta, ps_ui_m3_font_base(14));
        lv_obj_add_event_cb(ta, field_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    if (!any_editable) {
        ps_sys_note(card.body, PS_UI_TR(net_fields_locked));
        return;
    }
    (void)ps_sys_action(card.body, PS_UI_TR(apply_network_settings), apply_pressed, NULL,
                        PS_UI_M3_BUTTON_FILLED);
}

void ps_ui_cfg_reloaded(void) {
    ps_system_network_config_reload();
}
