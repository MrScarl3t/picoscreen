#include "config/ps_printers_int.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

bool ps_printers_copy_text(char *out, size_t cap, const char *text) {
    size_t length;
    if (out == NULL || cap == 0 || text == NULL) {
        return false;
    }
    length = strlen(text);
    if (length >= cap) {
        return false;
    }
    memcpy(out, text, length + 1);
    return true;
}

bool ps_printers_valid_name(const char *name) {
    const unsigned char *cursor;
    size_t length;
    if (name == NULL) {
        return false;
    }
    length = strlen(name);
    if (length == 0 || length >= PS_PRINTER_NAME_MAX) {
        return false;
    }
    for (cursor = (const unsigned char *)name; *cursor != '\0'; cursor++) {
        if (*cursor < 0x20u || *cursor == 0x7fu || *cursor == '|') {
            return false;
        }
    }
    return true;
}

bool ps_printers_valid_host(const char *host) {
    const unsigned char *cursor;
    size_t length;
    if (host == NULL) {
        return false;
    }
    length = strlen(host);
    if (length == 0 || length >= PS_PRINTER_HOST_MAX) {
        return false;
    }
    for (cursor = (const unsigned char *)host; *cursor != '\0'; cursor++) {
        if (*cursor <= 0x20u || *cursor == 0x7fu || *cursor == '|' || *cursor == '/' ||
            *cursor == '?' || *cursor == '#') {
            return false;
        }
    }
    return true;
}

bool ps_printers_valid_port(int32_t port) {
    return port >= 1 && port <= 65535;
}

bool ps_printers_parse_uint(const char *text, uint32_t minimum, uint32_t maximum, uint32_t *out) {
    uint32_t value = 0;
    size_t digits = 0;
    const char *cursor = text;
    if (cursor == NULL || *cursor == '\0') {
        return false;
    }
    while (*cursor != '\0') {
        if (!isdigit((unsigned char)*cursor)) {
            return false;
        }
        value = value * 10u + (uint32_t)(*cursor - '0');
        if (value > maximum) {
            return false;
        }
        digits++;
        cursor++;
    }
    if (digits == 0 || value < minimum) {
        return false;
    }
    *out = value;
    return true;
}

bool ps_printers_parse_url_host_port(const char *text, char *host, size_t host_cap, int32_t *port,
                                     bool *tls) {
    const char *cursor;
    const char *host_start;
    const char *host_end;
    const char *port_start;
    size_t length;
    uint32_t parsed_port = 80u;
    if (text == NULL || host == NULL || port == NULL || tls == NULL) {
        return false;
    }
    bool secure = strncmp(text, "https://", 8) == 0;
    if (!secure && strncmp(text, "http://", 7) != 0)
        return false;
    cursor = text + (secure ? 8 : 7);
    parsed_port = secure ? 443u : 80u;
    host_start = cursor;
    if (*host_start == '[') {
        host_start++;
        host_end = strchr(host_start, ']');
        if (host_end == NULL) {
            return false;
        }
        cursor = host_end + 1;
    } else {
        host_end = strpbrk(host_start, ":/?#");
        if (host_end == NULL) {
            host_end = host_start + strlen(host_start);
        }
        cursor = host_end;
    }
    length = (size_t)(host_end - host_start);
    if (length == 0 || length >= host_cap) {
        return false;
    }
    memcpy(host, host_start, length);
    host[length] = '\0';
    if (*cursor == ':') {
        port_start = cursor + 1;
        cursor = port_start;
        while (isdigit((unsigned char)*cursor)) {
            cursor++;
        }
        if (cursor == port_start) {
            return false;
        }
        {
            char port_text[8];
            size_t port_length = (size_t)(cursor - port_start);
            if (port_length >= sizeof(port_text)) {
                return false;
            }
            memcpy(port_text, port_start, port_length);
            port_text[port_length] = '\0';
            if (!ps_printers_parse_uint(port_text, 1u, 65535u, &parsed_port)) {
                return false;
            }
        }
    }
    if (*cursor != '\0' && !(*cursor == '/' && cursor[1] == '\0')) {
        return false;
    }
    if (!ps_printers_valid_host(host)) {
        return false;
    }
    *port = (int32_t)parsed_port;
    *tls = secure;
    return true;
}

bool ps_printers_format_url(const ps_printer_profile *profile, char *out, size_t cap) {
    const char *open = "";
    const char *close = "";
    int written;
    if (profile == NULL || out == NULL || cap == 0) {
        return false;
    }
    if (strchr(profile->host, ':') != NULL && profile->host[0] != '[') {
        open = "[";
        close = "]";
    }
    written = snprintf(out, cap, "%s://%s%s%s:%ld", profile->tls ? "https" : "http", open,
                       profile->host, close, (long)profile->port);
    return written >= 0 && (size_t)written < cap;
}
