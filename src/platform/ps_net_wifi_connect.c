#include "platform/ps_net_wifi_int.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A selected id is considered authenticated only with COMPLETED status. */
static int connected_network(const char *tool, const char *iface, int timeout_ms) {
    char text[WIFI_OUT_MAX];
    const char *args[] = {"status"};
    if (ps_wifi_wpa_run(tool, iface, args, 1, text, sizeof(text), timeout_ms) != 0)
        return -1;
    ps_wifi_state state = {0};
    bool got_state = false;
    ps_wifi_parse_status_text(text, &state, &got_state);
    if (!got_state || !state.connected)
        return -1;
    char *save = NULL;
    for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        if (strncmp(line, "id=", 3) == 0) {
            int id;
            if (ps_wifi_parse_network_id(line + 3, &id))
                return id;
        }
    }
    return -1;
}

static void restore_network(const char *tool, const char *iface, const char *new_id, int previous) {
    char reply[64];
    const char *remove[] = {"remove_network", new_id};
    (void)ps_wifi_wpa_run(tool, iface, remove, 2, reply, sizeof(reply), WIFI_CMD_TIMEOUT_MS);
    if (previous >= 0) {
        char id[16];
        snprintf(id, sizeof(id), "%d", previous);
        const char *select[] = {"select_network", id};
        (void)ps_wifi_wpa_run(tool, iface, select, 2, reply, sizeof(reply), WIFI_CMD_TIMEOUT_MS);
    }
}

/* Remove only duplicate unrestricted profiles after selecting the new one. */
static void remove_duplicate_networks(const char *tool, const char *iface, const char *ssid,
                                      int selected_id) {
    char list[WIFI_OUT_MAX];
    const char *args[] = {"list_networks"};
    if (ps_wifi_wpa_run(tool, iface, args, 1, list, sizeof(list), WIFI_CMD_TIMEOUT_MS) != 0)
        return;
    int64_t deadline = ps_wifi_now_ms() + 2000;
    char *line_state = NULL;
    for (char *line = strtok_r(list, "\n", &line_state); line;
         line = strtok_r(NULL, "\n", &line_state)) {
        char *end = NULL;
        long id = strtol(line, &end, 10);
        if (end == line || *end != '\t' || id < 0 || id >= 1000000 || id == selected_id)
            continue;
        char *name = end + 1;
        char *bssid = strchr(name, '\t');
        if (bssid == NULL)
            continue;
        *bssid++ = '\0';
        if (strcmp(name, ssid) != 0 || strncmp(bssid, "any\t", 4) != 0)
            continue;
        char id_text[16], reply[64];
        snprintf(id_text, sizeof(id_text), "%ld", id);
        const char *rm[] = {"remove_network", id_text};
        int remaining = (int)(deadline - ps_wifi_now_ms());
        if (remaining <= 0)
            break;
        (void)ps_wifi_wpa_run(tool, iface, rm, 2, reply, sizeof(reply), remaining);
    }
}

bool ps_wifi_connect(const char *ssid, const char *passphrase, char *notice, size_t cap) {
    if (notice && cap)
        notice[0] = '\0';
    if (!ps_wifi_valid_text(ssid, 64)) {
        ps_wifi_set_notice(notice, cap, "Invalid network name");
        return false;
    }
    const char *pass = passphrase ? passphrase : "";
    size_t pass_len = strlen(pass);
    if (pass_len > 0) {
        bool valid = pass_len >= 8 && pass_len <= 63;
        if (pass_len == 64) {
            valid = true;
            for (size_t i = 0; i < pass_len; i++) {
                char c = pass[i];
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
                    valid = false;
                    break;
                }
            }
        }
        if (!valid || !ps_wifi_valid_text(pass, 64)) {
            ps_wifi_set_notice(notice, cap, "Passphrase must be 8-63 chars or 64 hex");
            return false;
        }
    }
    char wpa_tool[WIFI_TOOL_PATH_MAX];
    if (!ps_wifi_build_wpa_tool(wpa_tool, sizeof(wpa_tool))) {
        ps_wifi_set_notice(notice, cap, "wpa_cli not found");
        return false;
    }
    char iface[24];
    ps_wifi_iface(iface, sizeof(iface));
    char buf[WIFI_OUT_MAX];
    int previous = connected_network(wpa_tool, iface, 500);
    const char *add_args[] = {"add_network"};
    if (ps_wifi_wpa_run(wpa_tool, iface, add_args, 1, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS) != 0) {
        ps_wifi_set_notice(notice, cap, "Unable to add network");
        return false;
    }
    int net_id = -1;
    if (!ps_wifi_parse_network_id(buf, &net_id) || net_id < 0) {
        ps_wifi_set_notice(notice, cap, "Unable to add network");
        return false;
    }
    char id_text[16];
    snprintf(id_text, sizeof(id_text), "%d", net_id);
    char ssid_arg[68];
    snprintf(ssid_arg, sizeof(ssid_arg), "\"%s\"", ssid);
    const char *ssid_cmd[] = {"set_network", id_text, "ssid", ssid_arg};
    if (!ps_wifi_wpa_ok_call(wpa_tool, iface, ssid_cmd, 4, buf, sizeof(buf))) {
        const char *rm[] = {"remove_network", id_text};
        (void)ps_wifi_wpa_run(wpa_tool, iface, rm, 2, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS);
        ps_wifi_set_notice(notice, cap, "Wi-Fi network rejected");
        return false;
    }
    if (pass_len == 0) {
        const char *km_cmd[] = {"set_network", id_text, "key_mgmt", "NONE"};
        if (!ps_wifi_wpa_ok_call(wpa_tool, iface, km_cmd, 4, buf, sizeof(buf))) {
            const char *rm[] = {"remove_network", id_text};
            (void)ps_wifi_wpa_run(wpa_tool, iface, rm, 2, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS);
            ps_wifi_set_notice(notice, cap, "Wi-Fi network rejected");
            return false;
        }
    } else {
        char psk_arg[68];
        snprintf(psk_arg, sizeof(psk_arg), pass_len == 64 ? "%s" : "\"%s\"", pass);
        const char *psk_cmd[] = {"set_network", id_text, "psk", psk_arg};
        const char *km_cmd[] = {"set_network", id_text, "key_mgmt", "WPA-PSK"};
        if (!ps_wifi_wpa_ok_call(wpa_tool, iface, psk_cmd, 4, buf, sizeof(buf)) ||
            !ps_wifi_wpa_ok_call(wpa_tool, iface, km_cmd, 4, buf, sizeof(buf))) {
            const char *rm[] = {"remove_network", id_text};
            (void)ps_wifi_wpa_run(wpa_tool, iface, rm, 2, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS);
            ps_wifi_set_notice(notice, cap, "Wi-Fi credentials rejected");
            return false;
        }
    }
    const char *enable_cmd[] = {"enable_network", id_text};
    const char *select_cmd[] = {"select_network", id_text};
    if (!ps_wifi_wpa_ok_call(wpa_tool, iface, enable_cmd, 2, buf, sizeof(buf)) ||
        !ps_wifi_wpa_ok_call(wpa_tool, iface, select_cmd, 2, buf, sizeof(buf))) {
        restore_network(wpa_tool, iface, id_text, previous);
        ps_wifi_set_notice(notice, cap, "Could not select Wi-Fi network");
        return false;
    }
    int64_t deadline = ps_wifi_now_ms() + 8000;
    bool connected = false;
    while (ps_wifi_now_ms() < deadline) {
        int remaining = (int)(deadline - ps_wifi_now_ms());
        if (remaining <= 0)
            break;
        if (connected_network(wpa_tool, iface, remaining < 500 ? remaining : 500) == net_id) {
            connected = true;
            break;
        }
        ps_wifi_sleep_ms(250);
    }
    if (!connected) {
        restore_network(wpa_tool, iface, id_text, previous);
        ps_wifi_set_notice(notice, cap, "Wi-Fi authentication timed out");
        return false;
    }
    remove_duplicate_networks(wpa_tool, iface, ssid, net_id);
    const char *save[] = {"save_config"};
    bool saved = ps_wifi_wpa_ok_call(wpa_tool, iface, save, 1, buf, sizeof(buf));
    char message[120];
    snprintf(message, sizeof(message), saved ? "Connected to %s" : "Connected to %s (not saved)",
             ssid);
    ps_wifi_set_notice(notice, cap, message);
    return true;
}

bool ps_wifi_disconnect(char *notice, size_t cap) {
    if (notice && cap)
        notice[0] = '\0';
    char wpa_tool[WIFI_TOOL_PATH_MAX];
    if (!ps_wifi_build_wpa_tool(wpa_tool, sizeof(wpa_tool))) {
        ps_wifi_set_notice(notice, cap, "wpa_cli not found");
        return false;
    }
    char iface[24];
    ps_wifi_iface(iface, sizeof(iface));
    char buf[WIFI_OUT_MAX];
    const char *args[] = {"disconnect"};
    if (!ps_wifi_wpa_ok_call(wpa_tool, iface, args, 1, buf, sizeof(buf))) {
        ps_wifi_set_notice(notice, cap, "Disconnect failed");
        return false;
    }
    ps_wifi_set_notice(notice, cap, "Wi-Fi disconnected");
    return true;
}
