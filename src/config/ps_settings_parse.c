#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/ps_settings.h"

static const char *skip_space(const char *text) {
    while (*text != '\0' && isspace((unsigned char)*text)) {
        text++;
    }
    return text;
}

static void parse_error(char *why, size_t why_cap, const char *message) {
    if (why != NULL && why_cap > 0) {
        snprintf(why, why_cap, "%s", message);
    }
}

static ps_err_t parse_color(const char *text, uint32_t *out) {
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

static ps_err_t parse_tenths(const char *text, int32_t *out) {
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

ps_err_t ps_setting_parse_text(ps_settings *settings, ps_setting_id id, const char *text, char *why,
                               size_t why_cap) {
    const ps_setting_meta *meta = ps_setting_meta_at(id);
    const char *start;
    char buffer[PS_SETTING_STRING_MAX];
    size_t length;
    if (settings == NULL || meta == NULL || text == NULL) {
        parse_error(why, why_cap, "invalid setting");
        return PS_ERR_INVALID;
    }
    start = skip_space(text);
    length = strlen(start);
    while (length > 0 && isspace((unsigned char)start[length - 1])) {
        length--;
    }
    if (length >= sizeof(buffer)) {
        parse_error(why, why_cap, "setting value is too long");
        return PS_ERR_TOO_LARGE;
    }
    memcpy(buffer, start, length);
    buffer[length] = '\0';
    if (meta->type == PS_SETTING_BOOL) {
        if (strcmp(buffer, "true") == 0) {
            return ps_setting_set_bool(settings, id, true);
        }
        if (strcmp(buffer, "false") == 0) {
            return ps_setting_set_bool(settings, id, false);
        }
        parse_error(why, why_cap, "expected true or false");
        return PS_ERR_INVALID;
    }
    if (meta->type == PS_SETTING_INT) {
        char *end = NULL;
        long value;
        if (id == PS_SET_THEME_MODE) {
            if (strcmp(buffer, "dark") == 0) {
                return ps_setting_set_int(settings, id, 2);
            }
            if (strcmp(buffer, "light") == 0) {
                return ps_setting_set_int(settings, id, 1);
            }
            if (strcmp(buffer, "system") == 0 || strcmp(buffer, "auto") == 0) {
                return ps_setting_set_int(settings, id, 0);
            }
        }
        if (id == PS_SET_MOTION_LEVEL) {
            if (strcmp(buffer, "off") == 0) {
                return ps_setting_set_int(settings, id, 0);
            }
            if (strcmp(buffer, "essential") == 0) {
                return ps_setting_set_int(settings, id, 1);
            }
            if (strcmp(buffer, "full") == 0 || strcmp(buffer, "expressive") == 0) {
                return ps_setting_set_int(settings, id, 2);
            }
        }
        if (id == PS_SET_PROFILE) {
            if (strcmp(buffer, "eco") == 0) {
                return ps_setting_set_int(settings, id, 0);
            }
            if (strcmp(buffer, "balanced") == 0) {
                return ps_setting_set_int(settings, id, 1);
            }
            if (strcmp(buffer, "full") == 0) {
                return ps_setting_set_int(settings, id, 2);
            }
            if (strcmp(buffer, "custom") == 0) {
                return ps_setting_set_int(settings, id, 3);
            }
        }
        if (id == PS_SET_LOG_LEVEL) {
            static const char *const LEVELS[] = {"trace", "debug", "info", "warn", "error"};
            size_t level;
            for (level = 0; level < sizeof(LEVELS) / sizeof(LEVELS[0]); level++) {
                if (strcmp(buffer, LEVELS[level]) == 0) {
                    return ps_setting_set_int(settings, id, (int32_t)level);
                }
            }
        }
        if (id == PS_SET_OVERVIEW_MODE) {
            static const char *const MODES[] = {"none", "status", "actions", "system"};
            size_t mode;
            for (mode = 0; mode < sizeof(MODES) / sizeof(MODES[0]); mode++) {
                if (strcmp(buffer, MODES[mode]) == 0) {
                    return ps_setting_set_int(settings, id, (int32_t)mode);
                }
            }
        }
        if (id == PS_SET_MOTION_SPEED) {
            if (strcmp(buffer, "fast") == 0) {
                return ps_setting_set_int(settings, id, 150);
            }
            if (strcmp(buffer, "normal") == 0) {
                return ps_setting_set_int(settings, id, 100);
            }
            if (strcmp(buffer, "slow") == 0) {
                return ps_setting_set_int(settings, id, 70);
            }
        }
        if (id == PS_SET_AUTO_SLEEP) {
            if (strcmp(buffer, "never") == 0 || strcmp(buffer, "Never") == 0) {
                return ps_setting_set_int(settings, id, 0);
            }
            if (strcmp(buffer, "5m") == 0) {
                return ps_setting_set_int(settings, id, 300);
            }
            if (strcmp(buffer, "10m") == 0) {
                return ps_setting_set_int(settings, id, 600);
            }
            if (strcmp(buffer, "30m") == 0) {
                return ps_setting_set_int(settings, id, 1800);
            }
        }
        if (id == PS_SET_FONT) {
            static const char *const FONTS[] = {"geometric", "sans", "mono", "material",
                                                "condensed"};
            size_t font;
            for (font = 0; font < sizeof(FONTS) / sizeof(FONTS[0]); font++) {
                if (strcmp(buffer, FONTS[font]) == 0) {
                    return ps_setting_set_int(settings, id, (int32_t)font);
                }
            }
        }
        if (id == PS_SET_ESTOP_MODE) {
            static const char *const MODES[] = {"prompt", "safe", "hard"};
            size_t mode;
            for (mode = 0; mode < sizeof(MODES) / sizeof(MODES[0]); mode++) {
                if (strcmp(buffer, MODES[mode]) == 0) {
                    return ps_setting_set_int(settings, id, (int32_t)mode);
                }
            }
        }
        if (id == PS_SET_FAULT_ATTENTION) {
            if (strcmp(buffer, "off") == 0) {
                return ps_setting_set_int(settings, id, 0);
            }
            if (strcmp(buffer, "steady") == 0) {
                return ps_setting_set_int(settings, id, 1);
            }
            if (strcmp(buffer, "pulse") == 0 || strcmp(buffer, "pulses") == 0 ||
                strcmp(buffer, "3pulses") == 0 || strcmp(buffer, "3_pulses") == 0) {
                return ps_setting_set_int(settings, id, 2);
            }
            if (strcmp(buffer, "glow") == 0) {
                return ps_setting_set_int(settings, id, 3);
            }
        }
        if (id == PS_SET_AMBIENT_MODE) {
            if (strcmp(buffer, "awake") == 0 || strcmp(buffer, "always") == 0 ||
                strcmp(buffer, "always_awake") == 0) {
                return ps_setting_set_int(settings, id, 0);
            }
            if (strcmp(buffer, "black") == 0 || strcmp(buffer, "false") == 0 ||
                strcmp(buffer, "off") == 0) {
                return ps_setting_set_int(settings, id, 1);
            }
            if (strcmp(buffer, "aod") == 0 || strcmp(buffer, "info") == 0 ||
                strcmp(buffer, "always_on") == 0 || strcmp(buffer, "true") == 0 ||
                strcmp(buffer, "on") == 0) {
                return ps_setting_set_int(settings, id, 2);
            }
        }
        if (id == PS_SET_AMBIENT_CONTENT) {
            if (strcmp(buffer, "full") == 0 || strcmp(buffer, "false") == 0 ||
                strcmp(buffer, "off") == 0) {
                return ps_setting_set_int(settings, id, 0);
            }
            if (strcmp(buffer, "minimal") == 0 || strcmp(buffer, "true") == 0 ||
                strcmp(buffer, "on") == 0) {
                return ps_setting_set_int(settings, id, 1);
            }
        }
        if (buffer[0] == '\0') {
            parse_error(why, why_cap, "expected an integer");
            return PS_ERR_INVALID;
        }
        value = strtol(buffer, &end, 10);
        if (end == NULL || *end != '\0' || value < meta->minimum || value > meta->maximum) {
            parse_error(why, why_cap, "integer is out of range");
            return PS_ERR_INVALID;
        }
        if (ps_setting_set_int(settings, id, (int32_t)value) != PS_OK) {
            parse_error(why, why_cap, "integer is not an allowed value");
            return PS_ERR_INVALID;
        }
        return PS_OK;
    }
    if (meta->type == PS_SETTING_DECIMAL) {
        int32_t tenths;
        if (parse_tenths(buffer, &tenths) != PS_OK) {
            parse_error(why, why_cap, "expected a decimal such as 4.3");
            return PS_ERR_INVALID;
        }
        if (ps_setting_set_int(settings, id, tenths) != PS_OK) {
            parse_error(why, why_cap, "expected 0, 3.5, 4.3, 5.0, or 7.0");
            return PS_ERR_INVALID;
        }
        return PS_OK;
    }
    if (meta->type == PS_SETTING_COLOR) {
        uint32_t color;
        if (parse_color(buffer, &color) != PS_OK) {
            parse_error(why, why_cap, "expected #RRGGBB");
            return PS_ERR_INVALID;
        }
        return ps_setting_set_color(settings, id, color);
    }
    if (length >= 2 && buffer[0] == '"' && buffer[length - 1] == '"') {
        buffer[length - 1] = '\0';
        memmove(buffer, buffer + 1, length - 1);
    }
    ps_err_t result = ps_setting_set_string(settings, id, buffer);
    if (result != PS_OK) {
        parse_error(why, why_cap,
                    result == PS_ERR_TOO_LARGE ? "string is too long" : "invalid string");
        return result;
    }
    return PS_OK;
}
