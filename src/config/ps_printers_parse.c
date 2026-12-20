#include "config/ps_printers_int.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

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
    if (!ps_printers_parse_uint(second + 1, 1u, 65535u, &port)) {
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

bool ps_printers_parse_text(char *text, ps_printers_store *store) {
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
            if (has_version || !ps_printers_parse_uint(value, 1u, 2u, &version)) {
                return false;
            }
            has_version = true;
        } else if (strcmp(key, "caps") == 0) {
            if (!ps_printers_caps_parse_line(value, profiles, count, has_caps)) {
                return false;
            }
        } else if (strcmp(key, "active") == 0) {
            uint32_t parsed;
            if (has_active || !ps_printers_parse_uint(value, 0u, PS_PRINTERS_MAX - 1u, &parsed)) {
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
