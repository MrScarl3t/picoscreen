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

static bool parse_uint(const char *text, uint32_t minimum, uint32_t maximum, uint32_t *out) {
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
            if (!parse_uint(port_text, 1u, 65535u, &parsed_port)) {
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

static size_t trim_line(char *line) {
    size_t length = strlen(line);
    size_t start = 0;
    while (start < length && isspace((unsigned char)line[start])) {
        start++;
    }
    while (length > start && isspace((unsigned char)line[length - 1])) {
        length--;
    }
    if (start > 0) {
        memmove(line, line + start, length - start);
    }
    line[length - start] = '\0';
    return length - start;
}

static bool parse_profile_line(char *value, ps_printer_profile *profile) {
    char *first;
    char *second;
    uint32_t port;
    first = strchr(value, '|');
    if (first == NULL) {
        return false;
    }
    *first = '\0';
    second = strchr(first + 1, '|');
    if (second == NULL) {
        return false;
    }
    *second = '\0';
    char *scheme = strchr(second + 1, '|');
    if (scheme != NULL) {
        *scheme++ = '\0';
        if (strcmp(scheme, "https") != 0)
            return false;
    }
    if (!ps_printers_valid_name(value) || !ps_printers_valid_host(first + 1)) {
        return false;
    }
    if (!parse_uint(second + 1, 1u, 65535u, &port)) {
        return false;
    }
    memset(profile, 0, sizeof(*profile));
    if (!ps_printers_copy_text(profile->name, sizeof(profile->name), value) ||
        !ps_printers_copy_text(profile->host, sizeof(profile->host), first + 1)) {
        return false;
    }
    profile->port = (int32_t)port;
    profile->tls = scheme != NULL;
    ps_printer_caps_default(&profile->caps);
    return true;
}

bool ps_printers_parse_text(char *text) {
    ps_printers_store *store = ps_printers_state();
    ps_printer_profile profiles[PS_PRINTERS_MAX];
    size_t count = 0;
    size_t active = 0;
    bool has_version = false;
    bool has_active = false;
    bool has_caps[PS_PRINTERS_MAX] = {false};
    char *cursor = text;
    memset(profiles, 0, sizeof(profiles));
    while (*cursor != '\0') {
        char *newline = strchr(cursor, '\n');
        char *line;
        char *separator;
        char *key;
        char *value;
        if (newline != NULL) {
            *newline = '\0';
        }
        line = cursor;
        cursor = newline != NULL ? newline + 1 : cursor + strlen(cursor);
        if (trim_line(line) == 0 || line[0] == '#' || line[0] == ';') {
            continue;
        }
        separator = strpbrk(line, ":=");
        if (separator == NULL) {
            return false;
        }
        *separator = '\0';
        key = line;
        value = separator + 1;
        trim_line(key);
        trim_line(value);
        if (strcmp(key, "version") == 0) {
            uint32_t version;
            if (has_version || !parse_uint(value, 1u, 2u, &version)) {
                return false;
            }
            has_version = true;
        } else if (strcmp(key, "caps") == 0) {
            if (!ps_printers_caps_parse_line(value, profiles, count, has_caps)) {
                return false;
            }
        } else if (strcmp(key, "active") == 0) {
            uint32_t parsed;
            if (has_active || !parse_uint(value, 0u, PS_PRINTERS_MAX - 1u, &parsed)) {
                return false;
            }
            active = (size_t)parsed;
            has_active = true;
        } else if (strcmp(key, "printer") == 0) {
            size_t index;
            if (count >= PS_PRINTERS_MAX) {
                return false;
            }
            if (!parse_profile_line(value, &profiles[count])) {
                return false;
            }
            for (index = 0; index < count; index++) {
                if (profiles[index].port == profiles[count].port &&
                    strcmp(profiles[index].host, profiles[count].host) == 0) {
                    return false;
                }
            }
            count++;
        } else {
            return false;
        }
    }
    if (!has_version || !has_active || count == 0 || active >= count) {
        return false;
    }
    memcpy(store->profiles, profiles, sizeof(profiles));
    store->count = count;
    store->active = active;
    return true;
}
