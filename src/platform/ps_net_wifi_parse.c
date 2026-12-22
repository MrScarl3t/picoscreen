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
static bool route_uses_iface(const char *cursor, const char *iface) {
    size_t iface_length = strlen(iface);
    bool device_next = false;
    while (*cursor) {
        cursor += strspn(cursor, " 	");
        size_t length = strcspn(cursor, " 	");
        if (device_next && length == iface_length && strncmp(cursor, iface, length) == 0)
            return true;
        device_next = length == 3 && strncmp(cursor, "dev", length) == 0;
        cursor += length;
    }
    return false;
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
                if (!iface[0] || route_uses_iface(cursor, iface)) {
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
