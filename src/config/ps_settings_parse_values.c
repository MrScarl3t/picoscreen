#include "config/ps_settings_parse_values.h"

ps_err_t ps_settings_parse_color(const char *text, uint32_t *out) {
    const char *cursor = text;
    uint32_t value = 0;
    size_t digits = 0;
    if (*cursor == '#') {
        cursor++;
    }
    while (*cursor != '\0') {
        int digit;
        if (*cursor >= '0' && *cursor <= '9') {
            digit = *cursor - '0';
        } else if (*cursor >= 'a' && *cursor <= 'f') {
            digit = *cursor - 'a' + 10;
        } else if (*cursor >= 'A' && *cursor <= 'F') {
            digit = *cursor - 'A' + 10;
        } else {
            return PS_ERR_INVALID;
        }
        value = (value << 4) | (uint32_t)digit;
        digits++;
        cursor++;
    }
    if (digits != 6) {
        return PS_ERR_INVALID;
    }
    *out = value;
    return PS_OK;
}

ps_err_t ps_settings_parse_tenths(const char *text, int32_t *out) {
    const char *cursor = text;
    int32_t whole = 0;
    int32_t fraction = 0;
    size_t digits = 0;
    if (*cursor < '0' || *cursor > '9') {
        return PS_ERR_INVALID;
    }
    while (*cursor >= '0' && *cursor <= '9') {
        if (digits >= 3) {
            return PS_ERR_INVALID;
        }
        whole = whole * 10 + (*cursor - '0');
        if (whole > 7) {
            return PS_ERR_INVALID;
        }
        digits++;
        cursor++;
    }
    if (*cursor == '.') {
        cursor++;
        if (*cursor < '0' || *cursor > '9') {
            return PS_ERR_INVALID;
        }
        fraction = *cursor - '0';
        cursor++;
    }
    if (*cursor != '\0') {
        return PS_ERR_INVALID;
    }
    *out = whole * 10 + fraction;
    return PS_OK;
}
