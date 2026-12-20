/* Purpose: Pure bounded parsers for wpa_cli/ip output and /proc/net/route text.
 * Ownership: Callers own all parsed output buffers; parser state is stack-local.
 * Threading: Reentrant and thread-safe; performs no I/O or allocation.
 * Lifetime: No heap; all scratch buffers live on the stack for the call.
 * Related: ps_net_wifi_int.h, ps_net_wifi.c, ps_net_wifi_cmd.c
 */
#include "platform/ps_net_wifi_int.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool next_token(const char **cursor, char *out, size_t cap) {
    const char *p = *cursor;
    size_t n = 0;
    while (*p == ' ' || *p == '\t')
        p++;
    while (p[n] && p[n] != ' ' && p[n] != '\t' && n + 1 < cap)
        n++;
    if (n == 0 || (p[n] && p[n] != ' ' && p[n] != '\t'))
        return false;
    memcpy(out, p, n);
    out[n] = '\0';
    *cursor = p + n;
    return true;
}

void ps_wifi_parse_status_text(const char *text, ps_wifi_state *st, bool *got_state) {
    const char *p = text;
    while (p && *p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        char line[160];
        ps_wifi_copy_line(line, sizeof(line), p, len);
        if (strncmp(line, "wpa_state=", 10) == 0) {
            *got_state = true;
            st->connected = strcmp(line + 10, "COMPLETED") == 0;
        } else if (strncmp(line, "ssid=", 5) == 0) {
            ps_wifi_copy_str(st->ssid, sizeof(st->ssid), line + 5);
        } else if (strncmp(line, "ip_address=", 11) == 0 && !st->ip[0]) {
            ps_wifi_copy_str(st->ip, sizeof(st->ip), line + 11);
        }
        if (!e)
            break;
        p = e + 1;
    }
}
void ps_wifi_parse_ipv4_inet(const char *text, char *out, size_t cap) {
    const char *p = text;
    if (!out || cap == 0)
        return;
    while (p && (p = strstr(p, "inet ")) != NULL) {
        p += 5;
        while (*p == ' ')
            p++;
        size_t n = 0;
        while (p[n] && p[n] != '/' && p[n] != ' ' && p[n] != '\n' && p[n] != '\t' && n + 1 < cap)
            n++;
        if (n > 0) {
            memcpy(out, p, n);
            out[n] = '\0';
            return;
        }
    }
}
void ps_wifi_parse_gateway(const char *text, const char *iface, char *out, size_t cap) {
    const char *p = text;
    char fallback[48] = {0};
    if (out && cap)
        out[0] = '\0';
    while (p && *p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        while (len > 0 && (*p == ' ' || *p == '\t')) {
            p++;
            len--;
        }
        if (len >= 12 && strncmp(p, "default via ", 12) == 0) {
            char line[256];
            char gw[48] = {0};
            ps_wifi_copy_line(line, sizeof(line), p, len);
            const char *cursor = line + 12;
            if (next_token(&cursor, gw, sizeof(gw)) && gw[0]) {
                char dev_match[64];
                snprintf(dev_match, sizeof(dev_match), " dev %s", iface);
                const char *match = strstr(line, dev_match);
                if (!iface[0] ||
                    (match != NULL && (match[sizeof(" dev ") - 1 + strlen(iface)] == '\0' ||
                                       match[sizeof(" dev ") - 1 + strlen(iface)] == ' '))) {
                    ps_wifi_copy_str(out, cap, gw);
                    return;
                }
                if (!fallback[0])
                    ps_wifi_copy_str(fallback, sizeof(fallback), gw);
            }
        }
        if (!e)
            break;
        p = e + 1;
    }
    if (fallback[0])
        ps_wifi_copy_str(out, cap, fallback);
}
static bool parse_hex_gateway(const char *hex, char *out, size_t cap) {
    if (!hex || strlen(hex) != 8)
        return false;
    for (int i = 0; i < 8; i++) {
        char c = hex[i];
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok)
            return false;
    }
    uint32_t value = (uint32_t)strtoul(hex, NULL, 16);
    if (value == 0)
        return false;
    snprintf(out, cap, "%u.%u.%u.%u", (unsigned)(value & 0xffu), (unsigned)((value >> 8) & 0xffu),
             (unsigned)((value >> 16) & 0xffu), (unsigned)((value >> 24) & 0xffu));
    return true;
}
void ps_wifi_parse_proc_gateway(const char *text, const char *iface, char *out, size_t cap) {
    const char *p = text;
    char fallback[48] = {0};
    if (out && cap)
        out[0] = '\0';
    while (p && *p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        char line[160];
        ps_wifi_copy_line(line, sizeof(line), p, len);
        char name[24], dest[16], gw[16], flags[16];
        const char *cursor = line;
        if (next_token(&cursor, name, sizeof(name)) && next_token(&cursor, dest, sizeof(dest)) &&
            next_token(&cursor, gw, sizeof(gw)) && next_token(&cursor, flags, sizeof(flags)) &&
            strcmp(dest, "00000000") == 0 && strcmp(gw, "00000000") != 0) {
            char *end = NULL;
            unsigned long fv = strtoul(flags, &end, 16);
            if (end && end != flags && *end == '\0' && (fv & 1u) != 0) {
                char conv[48];
                if (parse_hex_gateway(gw, conv, sizeof(conv))) {
                    if (!iface[0] || strcmp(name, iface) == 0) {
                        ps_wifi_copy_str(out, cap, conv);
                        return;
                    }
                    if (!fallback[0])
                        ps_wifi_copy_str(fallback, sizeof(fallback), conv);
                }
            }
        }
        if (!e)
            break;
        p = e + 1;
    }
    if (fallback[0])
        ps_wifi_copy_str(out, cap, fallback);
}
static void security_from_flags(const char *flags, char *out, size_t cap) {
    bool wpa3 = strstr(flags, "SAE") != NULL || strstr(flags, "WPA3") != NULL;
    bool wpa2 = strstr(flags, "WPA2") != NULL || strstr(flags, "RSN") != NULL;
    bool wpa = strstr(flags, "WPA-") != NULL || strstr(flags, "WPA ") != NULL;
    bool wep = strstr(flags, "WEP") != NULL;
    if (wpa3 && wpa2)
        ps_wifi_copy_str(out, cap, "WPA2/WPA3");
    else if (wpa3)
        ps_wifi_copy_str(out, cap, "WPA3");
    else if (wpa2)
        ps_wifi_copy_str(out, cap, "WPA2");
    else if (wpa)
        ps_wifi_copy_str(out, cap, "WPA");
    else if (wep)
        ps_wifi_copy_str(out, cap, "WEP");
    else
        ps_wifi_copy_str(out, cap, "Open");
}
static bool contains_escaped(const char *text, size_t len) {
    for (size_t i = 0; i + 1 < len; i++) {
        if (text[i] == '\\' && text[i + 1] == 'x')
            return true;
    }
    return false;
}
int ps_wifi_parse_scan_results(const char *text, ps_wifi_ap *out, size_t max, const char *current) {
    int count = 0;
    const char *p = text;
    if (!out || max == 0 || !text)
        return 0;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len > 0 && p[len - 1] == '\r')
            len--;
        if (len > 0 && strncmp(p, "bssid", 5) != 0) {
            const char *tabs[4];
            const char *q = p;
            size_t end = len;
            bool fields_ok = true;
            for (int i = 0; i < 4; i++) {
                if (q > p + end) {
                    fields_ok = false;
                    break;
                }
                const char *tab = memchr(q, '\t', (size_t)(p + end - q));
                if (!tab) {
                    fields_ok = false;
                    break;
                }
                tabs[i] = tab;
                q = tab + 1;
            }
            if (fields_ok) {
                const char *ssid = tabs[3] + 1;
                size_t ssid_len = (size_t)(p + end - ssid);
                if (ssid_len > 0 && ssid_len <= 64 && !contains_escaped(ssid, ssid_len)) {
                    char sig_buf[16];
                    size_t sig_len = (size_t)(tabs[2] - (tabs[1] + 1));
                    if (sig_len >= sizeof(sig_buf))
                        sig_len = sizeof(sig_buf) - 1;
                    memcpy(sig_buf, tabs[1] + 1, sig_len);
                    sig_buf[sig_len] = '\0';
                    int dbm = (int)strtol(sig_buf, NULL, 10);
                    if (dbm > 0)
                        dbm = 0;
                    if (dbm < -100)
                        dbm = -100;
                    uint8_t pct = (uint8_t)(dbm + 100);
                    char flags[96];
                    size_t flen = (size_t)(tabs[3] - (tabs[2] + 1));
                    ps_wifi_copy_line(flags, sizeof(flags), tabs[2] + 1, flen);
                    char ssid_text[65];
                    ps_wifi_copy_line(ssid_text, sizeof(ssid_text), ssid, ssid_len);
                    if (ssid_text[0]) {
                        int found = -1;
                        for (int i = 0; i < count; i++) {
                            if (strcmp(out[i].ssid, ssid_text) == 0) {
                                found = i;
                                break;
                            }
                        }
                        if (found >= 0) {
                            if (pct > out[found].signal_pct) {
                                out[found].signal_pct = pct;
                                out[found].signal_dbm = (int8_t)dbm;
                                security_from_flags(flags, out[found].security,
                                                    sizeof(out[found].security));
                            }
                        } else {
                            ps_wifi_ap *ap = NULL;
                            if ((size_t)count < max) {
                                ap = &out[count++];
                            } else {
                                size_t weakest = 0;
                                for (size_t i = 1; i < max; i++) {
                                    if (out[i].signal_pct < out[weakest].signal_pct)
                                        weakest = i;
                                }
                                if (pct > out[weakest].signal_pct)
                                    ap = &out[weakest];
                            }
                            if (ap != NULL) {
                                memset(ap, 0, sizeof(*ap));
                                ps_wifi_copy_str(ap->ssid, sizeof(ap->ssid), ssid_text);
                                ap->signal_dbm = (int8_t)dbm;
                                ap->signal_pct = pct;
                                security_from_flags(flags, ap->security, sizeof(ap->security));
                                ap->connected =
                                    current && current[0] && strcmp(ap->ssid, current) == 0;
                            }
                        }
                    }
                }
            }
        }
        if (!e)
            break;
        p = e + 1;
    }
    for (int i = 1; i < count; i++) {
        ps_wifi_ap key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].signal_pct < key.signal_pct) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }
    return count;
}
bool ps_wifi_valid_text(const char *s, size_t max_len) {
    if (!s)
        return false;
    size_t len = strlen(s);
    if (len == 0 || len > max_len)
        return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7f || c == '"' || c == '\\')
            return false;
    }
    return true;
}
bool ps_wifi_parse_network_id(const char *text, int *out_id) {
    const char *p = text;
    bool found = false;
    int value = 0;
    while (p && *p) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        char line[32];
        ps_wifi_copy_line(line, sizeof(line), p, len);
        char *end = NULL;
        long parsed = strtol(line, &end, 10);
        if (end && end != line && *end == '\0' && parsed >= 0 && parsed < 1000000) {
            value = (int)parsed;
            found = true;
        }
        if (!e)
            break;
        p = e + 1;
    }
    if (found)
        *out_id = value;
    return found;
}
