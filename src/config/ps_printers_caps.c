/*
 * Purpose: Validates, defaults, and parses last-known printer capability cache lines.
 * Ownership: Writes only into caller-owned cache/profile storage; no heap.
 * Threading: Pure helpers; callers serialize access to the printer store.
 * Lifetime: Strings live inside fixed profile structs for process lifetime.
 * Related: config/ps_printers.h, config/ps_printers_int.h, ps_printers_parse.c.
 */
#include "config/ps_printers_int.h"

#include <ctype.h>
#include <string.h>

static bool valid_cap_field(const char *text, size_t cap) {
    const unsigned char *cursor;
    if (text == NULL || cap == 0 || text[0] == '\0') {
        return false;
    }
    if (memchr(text, '\0', cap) == NULL) {
        return false;
    }
    for (cursor = (const unsigned char *)text; *cursor != '\0'; cursor++) {
        if (*cursor < 0x20u || *cursor >= 0x7fu || *cursor == '|') {
            return false;
        }
    }
    return true;
}

void ps_printer_caps_default(ps_printer_caps_cache *caps) {
    if (caps == NULL) {
        return;
    }
    memset(caps, 0, sizeof(*caps));
    (void)ps_printers_copy_text(caps->firmware, sizeof(caps->firmware), "unknown");
    (void)ps_printers_copy_text(caps->kinematics, sizeof(caps->kinematics), "unknown");
}

bool ps_printers_caps_valid(const ps_printer_caps_cache *caps) {
    if (caps == NULL) {
        return false;
    }
    return valid_cap_field(caps->firmware, sizeof(caps->firmware)) &&
           valid_cap_field(caps->kinematics, sizeof(caps->kinematics));
}

unsigned ps_printers_caps_flags(const ps_printer_caps_cache *caps) {
    unsigned flags = 0;
    if (caps == NULL) {
        return 0;
    }
    flags |= caps->job_queue ? 1u : 0u;
    flags |= caps->spoolman ? 2u : 0u;
    flags |= caps->update_manager ? 4u : 0u;
    flags |= caps->chamber ? 8u : 0u;
    flags |= caps->webcam ? 16u : 0u;
    flags |= caps->extruder_mpc ? 32u : 0u;
    flags |= caps->bed_mpc ? 64u : 0u;
    flags |= caps->history ? 128u : 0u;
    return flags;
}

static bool parse_flags(const char *text, unsigned *out) {
    unsigned value = 0;
    size_t digits = 0;
    const char *cursor = text;
    if (cursor == NULL || *cursor == '\0') {
        return false;
    }
    while (*cursor != '\0') {
        if (!isdigit((unsigned char)*cursor) || digits >= 3) {
            return false;
        }
        value = value * 10u + (unsigned)(*cursor - '0');
        if (value > 255u) {
            return false;
        }
        digits++;
        cursor++;
    }
    *out = value;
    return true;
}

bool ps_printers_caps_parse_line(char *value, ps_printer_profile *profiles, size_t count,
                                 bool *has_caps) {
    char *first;
    char *second;
    ps_printer_caps_cache caps;
    unsigned flags;
    if (profiles == NULL || has_caps == NULL || count == 0 || count > PS_PRINTERS_MAX ||
        has_caps[count - 1u]) {
        return false;
    }
    first = strchr(value, '|');
    if (first == NULL) {
        return false;
    }
    *first = '\0';
    second = strchr(first + 1, '|');
    if (second == NULL || strchr(second + 1, '|') != NULL) {
        return false;
    }
    *second = '\0';
    memset(&caps, 0, sizeof(caps));
    if (!ps_printers_copy_text(caps.firmware, sizeof(caps.firmware), value) ||
        !ps_printers_copy_text(caps.kinematics, sizeof(caps.kinematics), first + 1) ||
        !parse_flags(second + 1, &flags) || !ps_printers_caps_valid(&caps)) {
        return false;
    }
    caps.job_queue = (flags & 1u) != 0;
    caps.spoolman = (flags & 2u) != 0;
    caps.update_manager = (flags & 4u) != 0;
    caps.chamber = (flags & 8u) != 0;
    caps.webcam = (flags & 16u) != 0;
    caps.extruder_mpc = (flags & 32u) != 0;
    caps.bed_mpc = (flags & 64u) != 0;
    caps.history = (flags & 128u) != 0;
    profiles[count - 1u].caps = caps;
    has_caps[count - 1u] = true;
    return true;
}
