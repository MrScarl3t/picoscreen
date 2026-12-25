#include "platform/ps_net_wifi_int.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
                            bool incoming_connected =
                                current && current[0] && strcmp(ssid_text, current) == 0;
                            if ((size_t)count < max) {
                                ap = &out[count++];
                            } else {
                                size_t weakest = max;
                                for (size_t i = 0; i < max; i++) {
                                    if (out[i].connected)
                                        continue;
                                    if (weakest == max ||
                                        out[i].signal_pct < out[weakest].signal_pct)
                                        weakest = i;
                                }
                                if (weakest < max &&
                                    (incoming_connected || pct > out[weakest].signal_pct))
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
