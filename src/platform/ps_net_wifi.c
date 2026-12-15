/* Purpose: Cached Wi-Fi state plus explicit status/scan/connect/disconnect operations.
 * Ownership: Callers own output buffers; module owns one static status cache.
 * Threading: Single UI/app thread only; getters never fork; refresh/actions may fork bounded.
 * Lifetime: Cache lives for process lifetime; no heap; all command buffers stack-local.
 * Related: ps_net_wifi.h, ps_net_wifi_int.h, ps_net_wifi_cmd.c, ps_net_wifi_parse.c
 */
#include "platform/ps_net_wifi_int.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static ps_wifi_state s_cache;
static bool s_cache_valid;

void ps_wifi_read_proc_gateway(const char *iface, char *out, size_t cap) {
    char buf[2048];
    if (out && cap)
        out[0] = '\0';
    int fd = open("/proc/net/route", O_RDONLY);
    if (fd < 0)
        return;
    ssize_t n;
    do {
        n = read(fd, buf, sizeof(buf) - 1);
    } while (n < 0 && errno == EINTR);
    close(fd);
    if (n <= 0)
        return;
    buf[n] = '\0';
    ps_wifi_parse_proc_gateway(buf, iface, out, cap);
}

static void status_collect(ps_wifi_state *out) {
    memset(out, 0, sizeof(*out));
    out->status = PS_WIFI_UNAVAILABLE;
    char iface[24];
    ps_wifi_iface(iface, sizeof(iface));
    ps_wifi_copy_str(out->iface, sizeof(out->iface), iface);
    char ip_tool[WIFI_TOOL_PATH_MAX];
    char wpa_tool[WIFI_TOOL_PATH_MAX];
    bool have_ip = ps_wifi_build_ip_tool(ip_tool, sizeof(ip_tool));
    bool have_wpa = ps_wifi_build_wpa_tool(wpa_tool, sizeof(wpa_tool));
    if (!have_ip) {
        ps_wifi_set_notice(out->notice, sizeof(out->notice), "ip tool not found");
        return;
    }
    char buf[WIFI_OUT_MAX];
    char *const addr_args[] = {(char *)"-4",  (char *)"addr", (char *)"show",
                               (char *)"dev", (char *)iface,  NULL};
    int rc = ps_wifi_run_cmd(ip_tool, addr_args, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS);
    bool iface_found = rc == 0 && buf[0] != '\0';
    if (iface_found)
        ps_wifi_parse_ipv4_inet(buf, out->ip, sizeof(out->ip));
    if (rc == 0) {
        char *const route_args[] = {(char *)"route", (char *)"show", NULL};
        if (ps_wifi_run_cmd(ip_tool, route_args, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS) == 0)
            ps_wifi_parse_gateway(buf, iface, out->gateway, sizeof(out->gateway));
    }
    if (!out->gateway[0])
        ps_wifi_read_proc_gateway(iface, out->gateway, sizeof(out->gateway));
    if (!out->gateway[0]) {
        char *const route_args[] = {(char *)"route", NULL};
        if (ps_wifi_run_cmd(ip_tool, route_args, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS) == 0)
            ps_wifi_parse_gateway(buf, iface, out->gateway, sizeof(out->gateway));
    }
    if (!iface_found) {
        ps_wifi_set_notice(out->notice, sizeof(out->notice), "Network interface not found");
        return;
    }
    if (!have_wpa) {
        ps_wifi_set_notice(out->notice, sizeof(out->notice), "wpa_cli not found");
        return;
    }
    const char *status_args[] = {"status"};
    rc = ps_wifi_wpa_run(wpa_tool, iface, status_args, 1, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS);
    if (rc != 0 || strstr(buf, "Failed to connect") != NULL || strstr(buf, "Not running") != NULL) {
        ps_wifi_set_notice(out->notice, sizeof(out->notice), "Wi-Fi control unavailable");
        return;
    }
    bool got_state = false;
    ps_wifi_parse_status_text(buf, out, &got_state);
    if (!got_state) {
        ps_wifi_set_notice(out->notice, sizeof(out->notice), "Wi-Fi status unavailable");
        return;
    }
    out->status = PS_WIFI_READY;
}

void ps_wifi_status_refresh(void) {
    ps_wifi_state next;
    status_collect(&next);
    s_cache = next;
    s_cache_valid = true;
}

void ps_wifi_status_read(ps_wifi_state *out) {
    if (!out)
        return;
    if (s_cache_valid) {
        *out = s_cache;
        return;
    }
    memset(out, 0, sizeof(*out));
    out->status = PS_WIFI_UNAVAILABLE;
    ps_wifi_iface(out->iface, sizeof(out->iface));
    ps_wifi_set_notice(out->notice, sizeof(out->notice), "Status not refreshed");
}

int ps_wifi_scan(ps_wifi_ap *out, size_t max) {
    if (!out || max == 0)
        return -1;
    char wpa_tool[WIFI_TOOL_PATH_MAX];
    if (!ps_wifi_build_wpa_tool(wpa_tool, sizeof(wpa_tool)))
        return -1;
    char iface[24];
    ps_wifi_iface(iface, sizeof(iface));
    int64_t deadline = ps_wifi_now_ms() + WIFI_SCAN_BUDGET_MS;
    char buf[WIFI_OUT_MAX];
    char results[WIFI_OUT_MAX];
    char current[65] = {0};
    const char *status_args[] = {"status"};
    int rem = (int)(deadline - ps_wifi_now_ms());
    if (rem > 500)
        rem = 500;
    if (rem > 50 && ps_wifi_wpa_run(wpa_tool, iface, status_args, 1, buf, sizeof(buf), rem) == 0) {
        ps_wifi_state st;
        bool got = false;
        memset(&st, 0, sizeof(st));
        ps_wifi_parse_status_text(buf, &st, &got);
        if (got)
            ps_wifi_copy_str(current, sizeof(current), st.ssid);
    }
    const char *scan_args[] = {"scan"};
    rem = (int)(deadline - ps_wifi_now_ms());
    if (rem > 1200)
        rem = 1200;
    if (rem <= 50)
        return -1;
    int rc = ps_wifi_wpa_run(wpa_tool, iface, scan_args, 1, buf, sizeof(buf), rem);
    if (rc != 0 || strstr(buf, "Failed to connect") != NULL || strstr(buf, "Not running") != NULL)
        return -1;
    ps_wifi_sleep_ms(450);
    const char *results_args[] = {"scan_results"};
    bool have_results = false;
    for (int attempt = 0; attempt < 2; attempt++) {
        rem = (int)(deadline - ps_wifi_now_ms());
        if (rem <= 50)
            break;
        if (rem > 1100)
            rem = 1100;
        rc = ps_wifi_wpa_run(wpa_tool, iface, results_args, 1, results, sizeof(results), rem);
        if (rc == 0 && results[0] != '\0' && strstr(results, "FAIL") == NULL) {
            have_results = true;
            break;
        }
        ps_wifi_sleep_ms(200);
    }
    if (!have_results)
        return -1;
    int count = ps_wifi_parse_scan_results(results, out, max, current);
    if (count <= 0) {
        if (strncmp(results, "bssid", 5) == 0)
            return 0;
        return -1;
    }
    return count;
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
        snprintf(psk_arg, sizeof(psk_arg), "\"%s\"", pass);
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
        const char *rm[] = {"remove_network", id_text};
        (void)ps_wifi_wpa_run(wpa_tool, iface, rm, 2, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS);
        ps_wifi_set_notice(notice, cap, "Could not select Wi-Fi network");
        return false;
    }
    char message[120];
    snprintf(message, sizeof(message), "Connecting to %s", ssid);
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
