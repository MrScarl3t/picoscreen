/* Purpose: Cached Wi-Fi state plus explicit status/scan/connect/disconnect operations.
 * Ownership: Callers own output buffers; module owns one static status cache.
 * Threading: Cache accesses use a mutex; one worker executes bounded commands.
 * Lifetime: Cache lives for process lifetime; no heap; all command buffers stack-local.
 * Related: ps_net_wifi.h, ps_net_wifi_int.h, ps_net_wifi_cmd.c, ps_net_wifi_parse.c
 */
#include "platform/ps_net_wifi_int.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static ps_wifi_state s_cache;
static bool s_cache_valid;
static pthread_mutex_t s_cache_lock = PTHREAD_MUTEX_INITIALIZER;

void ps_wifi_read_proc_gateway(const char *iface, char *out, size_t cap) {
    char line[512];
    if (out && cap)
        out[0] = '\0';
    FILE *file = fopen("/proc/net/route", "re");
    if (file == NULL)
        return;
    char fallback[48] = {0};
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strlen(line) == sizeof(line) - 1 && strchr(line, '\n') == NULL) {
            int byte;
            while ((byte = fgetc(file)) != '\n' && byte != EOF) {
            }
            continue;
        }
        char gateway[48];
        char name[24];
        ps_wifi_parse_proc_gateway(line, iface, gateway, sizeof(gateway));
        const char *end = line;
        while (*end && *end != ' ' && *end != '\t' && *end != '\n')
            end++;
        size_t name_len = (size_t)(end - line);
        if (name_len >= sizeof(name))
            continue;
        memcpy(name, line, name_len);
        name[name_len] = '\0';
        if (gateway[0] && name_len > 0) {
            if (strcmp(name, iface) == 0 || !iface[0]) {
                ps_wifi_copy_str(out, cap, gateway);
                break;
            }
            if (!fallback[0])
                ps_wifi_copy_str(fallback, sizeof(fallback), gateway);
        }
    }
    if (out && cap && !out[0])
        ps_wifi_copy_str(out, cap, fallback);
    fclose(file);
}

static void read_dns(char *out, size_t cap) {
    FILE *file = fopen("/etc/resolv.conf", "re");
    if (!file)
        return;
    char line[256];
    unsigned found = 0;
    for (unsigned i = 0; i < 32 && found < 2 && fgets(line, sizeof(line), file); i++) {
        char address[INET6_ADDRSTRLEN];
        unsigned char binary[16];
        if (sscanf(line, " nameserver %45s", address) != 1 ||
            (inet_pton(AF_INET, address, binary) != 1 && inet_pton(AF_INET6, address, binary) != 1))
            continue;
        size_t used = strlen(out);
        snprintf(out + used, cap - used, "%s%s", found ? ", " : "", address);
        found++;
    }
    fclose(file);
}

const char *ps_wifi_lan_adapter(const char *device_path) {
    return device_path && strstr(device_path, "/usb") ? "USB LAN" : "Native LAN";
}

static bool sysfs_value(const char *root, const char *iface, const char *name,
                        const char *expected) {
    char path[512], value[32];
    int length = snprintf(path, sizeof(path), "%s/%s/%s", root, iface, name);
    if (length < 0 || (size_t)length >= sizeof(path))
        return false;
    FILE *file = fopen(path, "re");
    if (!file)
        return false;
    bool match =
        fgets(value, sizeof(value), file) && strncmp(value, expected, strlen(expected)) == 0;
    fclose(file);
    return match;
}

void ps_wifi_collect_lan(const char *root, const struct ifaddrs *addresses, ps_wifi_state *out) {
    out->lan_connected = false;
    out->lan_iface[0] = out->lan_ip[0] = out->lan_adapter[0] = 0;
    DIR *dir = opendir(root);
    if (!dir)
        return;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        const char *name = entry->d_name;
        if (name[0] == '.' || strcmp(name, "lo") == 0 || strlen(name) >= sizeof(out->lan_iface))
            continue;
        char path[512], device[512];
        if (snprintf(path, sizeof(path), "%s/%s/wireless", root, name) >= (int)sizeof(path) ||
            access(path, F_OK) == 0)
            continue;
        if (snprintf(path, sizeof(path), "%s/%s/phy80211", root, name) >= (int)sizeof(path) ||
            access(path, F_OK) == 0)
            continue;
        if (snprintf(path, sizeof(path), "%s/%s/device", root, name) >= (int)sizeof(path))
            continue;
        ssize_t length = readlink(path, device, sizeof(device) - 1);
        if (length < 0 || (size_t)length >= sizeof(device) - 1)
            continue;
        device[length] = 0;
        bool linked =
            sysfs_value(root, name, "operstate", "up") && sysfs_value(root, name, "carrier", "1");
        if (out->lan_iface[0] && !linked)
            continue;
        ps_wifi_copy_str(out->lan_iface, sizeof(out->lan_iface), name);
        ps_wifi_copy_str(out->lan_adapter, sizeof(out->lan_adapter), ps_wifi_lan_adapter(device));
        out->lan_connected = linked;
        out->lan_ip[0] = 0;
        for (const struct ifaddrs *address = addresses; address; address = address->ifa_next) {
            if (address->ifa_addr && address->ifa_addr->sa_family == AF_INET &&
                strcmp(address->ifa_name, name) == 0) {
                const struct sockaddr_in *ipv4 = (const struct sockaddr_in *)address->ifa_addr;
                inet_ntop(AF_INET, &ipv4->sin_addr, out->lan_ip, sizeof(out->lan_ip));
                break;
            }
        }
        if (linked)
            break;
    }
    closedir(dir);
}

static bool wpa_output_failed(const char *text, int rc) {
    const char *p;
    if (rc != 0)
        return true;
    if (!text)
        return false;
    p = text;
    while (*p) {
        const char *e = strchr(p, '\n');
        const char *start = p;
        size_t length = e ? (size_t)(e - p) : strlen(p);
        while (length > 0 && (*start == ' ' || *start == '\t' || *start == '\r')) {
            start++;
            length--;
        }
        while (length > 0 &&
               (start[length - 1] == '\r' || start[length - 1] == ' ' || start[length - 1] == '\t'))
            length--;
        if ((length >= 4 && strncmp(start, "FAIL", 4) == 0) ||
            (length >= 17 && strncmp(start, "Failed to connect", 17) == 0) ||
            (length >= 11 && strncmp(start, "Not running", 11) == 0))
            return true;
        if (!e)
            break;
        p = e + 1;
    }
    return false;
}

static void status_collect(ps_wifi_state *out) {
    memset(out, 0, sizeof(*out));
    out->status = PS_WIFI_UNAVAILABLE;
    char iface[24];
    ps_wifi_iface(iface, sizeof(iface));
    ps_wifi_copy_str(out->iface, sizeof(out->iface), iface);
    struct ifaddrs *addresses = NULL;
    (void)getifaddrs(&addresses);
    ps_wifi_collect_lan("/sys/class/net", addresses, out);
    if (addresses)
        freeifaddrs(addresses);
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
    if (!iface_found) {
        ps_wifi_set_notice(out->notice, sizeof(out->notice), "Network interface not found");
        return;
    }
    ps_wifi_read_proc_gateway(iface, out->gateway, sizeof(out->gateway));
    if (out->ip[0])
        read_dns(out->dns, sizeof(out->dns));
    if (!have_wpa) {
        ps_wifi_set_notice(out->notice, sizeof(out->notice), "wpa_cli not found");
        return;
    }
    const char *status_args[] = {"status"};
    rc = ps_wifi_wpa_run(wpa_tool, iface, status_args, 1, buf, sizeof(buf), WIFI_CMD_TIMEOUT_MS);
    if (wpa_output_failed(buf, rc)) {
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
    if (out->connected) {
        const char *signal_args[] = {"signal_poll"};
        if (ps_wifi_wpa_run(wpa_tool, iface, signal_args, 1, buf, sizeof(buf),
                            WIFI_CMD_TIMEOUT_MS) == 0) {
            int signal;
            const char *rssi = strstr(buf, "RSSI=");
            if (rssi && sscanf(rssi, "RSSI=%d", &signal) == 1 && signal >= -127 && signal < 0)
                out->signal_dbm = (int8_t)signal;
        }
    }
}

void ps_wifi_status_refresh(void) {
    ps_wifi_state next;
    status_collect(&next);
    pthread_mutex_lock(&s_cache_lock);
    s_cache = next;
    s_cache_valid = true;
    pthread_mutex_unlock(&s_cache_lock);
}

void ps_wifi_status_read(ps_wifi_state *out) {
    if (!out)
        return;
    pthread_mutex_lock(&s_cache_lock);
    bool valid = s_cache_valid;
    if (valid)
        *out = s_cache;
    pthread_mutex_unlock(&s_cache_lock);
    if (valid)
        return;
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
    if (wpa_output_failed(buf, rc))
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
        if (rc == 0 && results[0] != '\0' && !wpa_output_failed(results, rc)) {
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
