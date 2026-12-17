/*
 * Purpose: Implements smart filename shortening and extension classification (no heap).
 * Ownership: Stateless helpers writing only to caller-provided buffers.
 * Thread/reentrancy: Reentrant; all state is stack-local and bounded.
 * Allocation/lifetime: No allocation; work buffer is fixed-size on the stack.
 * Related: ui/screens/ps_print_titles.h, ui/screens/ps_print_badge.c
 */
#include "ui/screens/ps_print_titles.h"

#include <stdbool.h>
#include <string.h>

#define PS_TITLE_WORK_MAX 192

static char lower_char(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static bool token_eq_ci(const char *text, size_t len, const char *literal) {
    size_t i = 0;
    if (!text || !literal || strlen(literal) != len)
        return false;
    while (i < len) {
        if (lower_char(text[i]) != lower_char(literal[i]))
            return false;
        i++;
    }
    return true;
}

static bool token_has_prefix_ci(const char *text, size_t len, const char *prefix) {
    size_t plen = strlen(prefix);
    size_t i = 0;
    if (!text || len < plen)
        return false;
    while (i < plen) {
        if (lower_char(text[i]) != lower_char(prefix[i]))
            return false;
        i++;
    }
    return true;
}

static bool token_is_material(const char *text, size_t len) {
    static const char *const exact[] = {"PLA", "PETG", "ABS",   "ASA",  "TPU", "TPE",
                                        "PC",  "PA",   "NYLON", "HIPS", "PVA", "PVB"};
    static const char *const bases[] = {"PLA", "PETG", "ABS", "ASA", "TPU", "PC", "PA", "NYLON"};
    for (size_t i = 0; i < sizeof(exact) / sizeof(exact[0]); i++) {
        if (token_eq_ci(text, len, exact[i]))
            return true;
    }
    for (size_t i = 0; i < sizeof(bases) / sizeof(bases[0]); i++) {
        size_t blen = strlen(bases[i]);
        if (len > blen + 1u && token_has_prefix_ci(text, len, bases[i]) &&
            (text[blen] == '-' || text[blen] == '/'))
            return true;
    }
    return false;
}

/* Matches layer-height tokens such as 0.16mm, 0.2mm or .20MM. */
static bool token_is_layer_height(const char *text, size_t len) {
    size_t digits = 0;
    size_t dots = 0;
    if (!text || len < 4)
        return false;
    if (lower_char(text[len - 1]) != 'm' || lower_char(text[len - 2]) != 'm')
        return false;
    for (size_t i = 0; i + 2 < len; i++) {
        char c = text[i];
        if (is_digit(c)) {
            digits++;
        } else if (c == '.') {
            dots++;
            if (dots > 1)
                return false;
        } else {
            return false;
        }
    }
    return digits > 0 && dots == 1;
}

/* Matches duration tokens such as 2h35m, 18m41s, 1d2h or 35m. */
static bool token_is_duration(const char *text, size_t len) {
    size_t i = 0;
    int parts = 0;
    if (!text || len == 0)
        return false;
    while (i < len) {
        size_t start = i;
        while (i < len && is_digit(text[i]))
            i++;
        if (i == start || i >= len)
            return false;
        char unit = lower_char(text[i++]);
        if (unit != 'd' && unit != 'h' && unit != 'm' && unit != 's')
            return false;
        parts++;
    }
    return parts > 0;
}

static bool token_is_redundant_suffix(const char *text, size_t len) {
    return token_is_material(text, len) || token_is_layer_height(text, len) ||
           token_is_duration(text, len);
}

static void copy_truncated(char *out, size_t cap, const char *src) {
    size_t len;
    if (!out || cap == 0)
        return;
    src = src ? src : "";
    len = strlen(src);
    if (len >= cap)
        len = cap - 1;
    memcpy(out, src, len);
    out[len] = '\0';
}

void ps_print_smart_title(const char *filename, char *out, size_t cap) {
    char work[PS_TITLE_WORK_MAX];
    const char *base;
    const char *end;
    const char *dot;
    size_t len = 0;
    if (!out || cap == 0)
        return;
    out[0] = '\0';
    if (!filename || filename[0] == '\0')
        return;

    base = filename;
    for (const char *p = filename; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
    }
    end = base + strlen(base);
    dot = NULL;
    for (const char *p = end; p > base; p--) {
        if (p[-1] == '.') {
            dot = p - 1;
            break;
        }
    }
    if (dot && dot > base)
        end = dot;

    for (const char *p = base; p < end && len + 1 < sizeof(work); p++) {
        char c = *p;
        if (c == '+' || c == '_' || is_space(c))
            c = ' ';
        if (c == ' ') {
            if (len == 0 || work[len - 1] == ' ')
                continue;
        }
        work[len++] = c;
    }
    while (len > 0 && work[len - 1] == ' ')
        len--;
    work[len] = '\0';

    for (int guard = 0; guard < 16 && len > 0; guard++) {
        size_t start = len;
        while (start > 0 && work[start - 1] != ' ')
            start--;
        if (!token_is_redundant_suffix(work + start, len - start))
            break;
        if (start == 0) {
            len = 0;
            work[0] = '\0';
            break;
        }
        work[start - 1] = '\0';
        len = start - 1;
    }

    if (len == 0) {
        copy_truncated(out, cap, filename);
        return;
    }
    copy_truncated(out, cap, work);
}

static bool ext_ieq(const char *ext, const char *wanted) {
    return token_eq_ci(ext, strlen(ext), wanted);
}

ps_print_file_type ps_print_file_type_of(const char *filename) {
    const char *base;
    const char *dot = NULL;
    if (!filename || filename[0] == '\0')
        return PS_PRINT_FILE_UNKNOWN;
    base = filename;
    for (const char *p = filename; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
    }
    for (const char *p = base; *p != '\0'; p++) {
        if (*p == '.')
            dot = p;
    }
    if (!dot || dot[1] == '\0')
        return PS_PRINT_FILE_UNKNOWN;
    dot++;
    if (ext_ieq(dot, "gcode") || ext_ieq(dot, "gco") || ext_ieq(dot, "g"))
        return PS_PRINT_FILE_GCODE;
    if (ext_ieq(dot, "3mf"))
        return PS_PRINT_FILE_3MF;
    if (ext_ieq(dot, "txt") || ext_ieq(dot, "cfg") || ext_ieq(dot, "log") || ext_ieq(dot, "md") ||
        ext_ieq(dot, "ini") || ext_ieq(dot, "json") || ext_ieq(dot, "yaml") || ext_ieq(dot, "yml"))
        return PS_PRINT_FILE_TEXT;
    return PS_PRINT_FILE_UNKNOWN;
}

const char *ps_print_file_type_label(ps_print_file_type type) {
    switch (type) {
    case PS_PRINT_FILE_GCODE:
        return "GCODE";
    case PS_PRINT_FILE_3MF:
        return "3MF";
    case PS_PRINT_FILE_TEXT:
        return "TXT";
    default:
        return "N/A";
    }
}
