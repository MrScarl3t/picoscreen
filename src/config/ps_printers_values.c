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

static bool host_range_valid(const char *text, size_t length) {
    for (size_t i = 0; i < length; i++) {
        unsigned char cursor = (unsigned char)text[i];
        if (cursor <= 0x20u || cursor == 0x7fu || cursor == '|' || cursor == '/' || cursor == '?' ||
            cursor == '#' || cursor == '[' || cursor == ']') {
            return false;
        }
    }
    return true;
}

static bool valid_ipv4_literal(const char *text, size_t length) {
    size_t octets = 0;
    size_t index = 0;
    while (index < length) {
        size_t start = index;
        unsigned value = 0;
        while (index < length && text[index] != '.') {
            if (!isdigit((unsigned char)text[index]) || index - start >= 3) {
                return false;
            }
            value = value * 10u + (unsigned)(text[index] - '0');
            index++;
        }
        if (index == start || value > 255u) {
            return false;
        }
        octets++;
        if (index < length) {
            index++;
            if (index == length) {
                return false;
            }
        }
    }
    return octets == 4;
}

static bool valid_ipv6_literal(const char *text, size_t length) {
    size_t groups = 0;
    size_t index = 0;
    bool compressed = false;
    if (length < 2) {
        return false;
    }
    if (text[0] == ':') {
        if (text[1] != ':') {
            return false;
        }
        compressed = true;
        index = 2;
        if (index == length) {
            return true;
        }
    }
    while (index < length) {
        size_t start = index;
        while (index < length && text[index] != ':') {
            index++;
        }
        size_t segment_length = index - start;
        if (segment_length == 0) {
            return false;
        }
        if (memchr(text + start, '.', segment_length) != NULL) {
            if (index != length || !valid_ipv4_literal(text + start, segment_length)) {
                return false;
            }
            if ((!compressed && groups != 6) || groups > 6) {
                return false;
            }
            groups += 2;
            return compressed || groups == 8;
        }
        if (segment_length > 4) {
            return false;
        }
        for (size_t i = start; i < index; i++) {
            if (!isxdigit((unsigned char)text[i])) {
                return false;
            }
        }
        groups++;
        if (groups > 8) {
            return false;
        }
        if (index < length) {
            if (index + 1 < length && text[index + 1] == ':') {
                if (compressed) {
                    return false;
                }
                compressed = true;
                index += 2;
                if (index == length) {
                    break;
                }
            } else {
                index++;
                if (index == length) {
                    return false;
                }
            }
        }
    }
    if (compressed) {
        return groups >= 1 && groups <= 7;
    }
    return groups == 8;
}

bool ps_printers_valid_host(const char *host) {
    size_t length;
    if (host == NULL) {
        return false;
    }
    length = strlen(host);
    if (length == 0 || length >= PS_PRINTER_HOST_MAX) {
        return false;
    }
    if (host[0] == '[') {
        if (length < 4 || host[length - 1] != ']') {
            return false;
        }
        return host_range_valid(host + 1, length - 2) && valid_ipv6_literal(host + 1, length - 2);
    }
    if (!host_range_valid(host, length)) {
        return false;
    }
    if (strchr(host, ':') != NULL) {
        return valid_ipv6_literal(host, length);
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
