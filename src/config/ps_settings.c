#include "config/ps_settings.h"

#include "core/ps_budget.h"
#include "ps_build_config.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define X(id, key, type, def, min, max, section, alias) \
    {PS_SET_##id, key, type, def, min, max, section, alias},
static const ps_setting_meta SETTINGS[] = {PS_SETTINGS(X)};
#undef X

#define X(id, key, section, def) {PS_MODULE_##id, key, section, def},
static const ps_module_meta MODULES[] = {PS_MODULES(X)};
#undef X

static bool copy_text(char *out, size_t cap, const char *text) {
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

static void set_error(char *why, size_t why_cap, const char *message) {
    if (why != NULL && why_cap > 0) {
        snprintf(why, why_cap, "%s", message);
    }
}

static bool valid_rotation(int32_t value) {
    return value == 0 || value == 90 || value == 180 || value == 270;
}

static bool valid_diagonal_tenths(int32_t value) {
    return value == 0 || value == 35 || value == 43 || value == 50 || value == 70;
}

static const ps_setting_meta *tier_motion_meta(ps_setting_id id) {
    static const ps_setting_meta motion[] = {
        {PS_SET_MOTION_LEVEL, "motion_level", PS_SETTING_INT, "off", 0, 2, "theme", ""},
        {PS_SET_MOTION_LEVEL, "motion_level", PS_SETTING_INT, "essential", 0, 2, "theme", ""},
        {PS_SET_MOTION_LEVEL, "motion_level", PS_SETTING_INT, "expressive", 0, 2, "theme", ""},
    };
    static const ps_setting_meta animations[] = {
        {PS_SET_ANIMATIONS, "animations", PS_SETTING_BOOL, "false", 0, 0, "ui", ""},
        {PS_SET_ANIMATIONS, "animations", PS_SETTING_BOOL, "true", 0, 0, "ui", ""},
    };
    const ps_tier_budget *tier = ps_tier_current();
    ps_motion_policy policy = tier != NULL ? tier->motion : PS_MOTION_OFF;
    if (id == PS_SET_MOTION_LEVEL) {
        return policy == PS_MOTION_ESSENTIAL    ? &motion[1]
               : policy == PS_MOTION_EXPRESSIVE ? &motion[2]
                                                : &motion[0];
    }
    if (id == PS_SET_ANIMATIONS) {
        return policy != PS_MOTION_OFF ? &animations[1] : &animations[0];
    }
    return NULL;
}

const ps_setting_meta *ps_setting_meta_at(ps_setting_id id) {
    const ps_setting_meta *tier_meta;
    if (id < 0 || id >= PS_SET_COUNT) {
        return NULL;
    }
    tier_meta = tier_motion_meta(id);
    if (tier_meta != NULL) {
        return tier_meta;
    }
    return &SETTINGS[id];
}

ps_setting_status ps_setting_status_at(ps_setting_id id) {
    if (id < 0 || id >= PS_SET_COUNT) {
        return PS_SETTING_STATUS_COUNT;
    }
    switch (id) {
    case PS_SET_LIGHT_COUNT:
    case PS_SET_LOG_LEVEL:
    case PS_SET_TOUCH_BEEP:
    case PS_SET_BED_MESH_3D:
    case PS_SET_SHAPER_GRAPH:
    case PS_SET_POLL_RATE_HZ:
    case PS_SET_LOW_POWER_POLL:
    case PS_SET_GCODE_PREVIEW:
    case PS_SET_HOST_STATS:
    case PS_SET_PRINT_HISTORY:
    case PS_SET_CONSOLE_HISTORY:
    case PS_SET_SCREENSAVER:
    case PS_SET_CHANGED_ONLY:
    case PS_SET_CONSOLE_LIMIT:
    case PS_SET_DEBUG_OVERLAY:
    case PS_SET_TOUCH_TARGETS:
    case PS_SET_AMBIENT_CONTENT:
        return PS_SETTING_STATUS_DISABLED;
    default:
        return PS_SETTING_STATUS_SUPPORTED;
    }
}

const ps_module_meta *ps_module_meta_at(ps_module_id id) {
    if (id < 0 || id >= PS_MODULE_COUNT) {
        return NULL;
    }
    return &MODULES[id];
}

ps_setting_id ps_setting_find(const char *section, const char *key) {
    size_t index;
    if (section == NULL || key == NULL) {
        return PS_SET_COUNT;
    }
    for (index = 0; index < (size_t)PS_SET_COUNT; index++) {
        if (strcmp(SETTINGS[index].section, section) != 0) {
            continue;
        }
        if (strcmp(SETTINGS[index].key, key) == 0 ||
            (SETTINGS[index].alias[0] != '\0' && strcmp(SETTINGS[index].alias, key) == 0)) {
            return SETTINGS[index].id;
        }
    }
    return PS_SET_COUNT;
}

ps_module_id ps_module_find(const char *section, const char *key) {
    size_t index;
    if (section == NULL || key == NULL) {
        return PS_MODULE_COUNT;
    }
    for (index = 0; index < (size_t)PS_MODULE_COUNT; index++) {
        if (strcmp(section, "modules") != 0 && strcmp(section, MODULES[index].section) != 0) {
            continue;
        }
        if (strcmp(MODULES[index].key, key) == 0) {
            return MODULES[index].id;
        }
    }
    return PS_MODULE_COUNT;
}

bool ps_setting_get_bool(const ps_settings *settings, ps_setting_id id) {
    if (settings == NULL || id < 0 || id >= PS_SET_COUNT ||
        settings->values[id].type != PS_SETTING_BOOL) {
        return false;
    }
    return settings->values[id].value.boolean;
}

int32_t ps_setting_get_int(const ps_settings *settings, ps_setting_id id) {
    if (settings == NULL || id < 0 || id >= PS_SET_COUNT ||
        (settings->values[id].type != PS_SETTING_INT &&
         settings->values[id].type != PS_SETTING_BOOL &&
         settings->values[id].type != PS_SETTING_DECIMAL)) {
        return 0;
    }
    if (settings->values[id].type == PS_SETTING_BOOL) {
        return settings->values[id].value.boolean ? 1 : 0;
    }
    return settings->values[id].value.integer;
}

uint32_t ps_setting_get_color(const ps_settings *settings, ps_setting_id id) {
    if (settings == NULL || id < 0 || id >= PS_SET_COUNT ||
        settings->values[id].type != PS_SETTING_COLOR) {
        return 0;
    }
    return settings->values[id].value.color;
}

/* Only string access needs the compact index. No pointers survive a settings copy. */
static size_t string_index(ps_setting_id id) {
    size_t slot = 0;
    for (ps_setting_id i = 0; i < id; i++)
        if (SETTINGS[i].type == PS_SETTING_STRING)
            slot++;
    return slot;
}

const char *ps_setting_get_string(const ps_settings *settings, ps_setting_id id) {
    if (settings == NULL || id < 0 || id >= PS_SET_COUNT ||
        SETTINGS[id].type != PS_SETTING_STRING || settings->values[id].type != PS_SETTING_STRING) {
        return "";
    }
    return settings->strings[string_index(id)];
}

ps_err_t ps_setting_set_bool(ps_settings *settings, ps_setting_id id, bool value) {
    if (settings == NULL || id < 0 || id >= PS_SET_COUNT ||
        settings->values[id].type != PS_SETTING_BOOL) {
        return PS_ERR_INVALID;
    }
    settings->values[id].value.boolean = value;
    return PS_OK;
}

ps_err_t ps_setting_set_int(ps_settings *settings, ps_setting_id id, int32_t value) {
    const ps_setting_meta *meta = ps_setting_meta_at(id);
    if (settings == NULL || meta == NULL ||
        (settings->values[id].type != PS_SETTING_INT &&
         settings->values[id].type != PS_SETTING_DECIMAL) ||
        value < meta->minimum || value > meta->maximum) {
        return PS_ERR_INVALID;
    }
    if (id == PS_SET_DISPLAY_ROTATE && !valid_rotation(value)) {
        return PS_ERR_INVALID;
    }
    if (id == PS_SET_SCREEN_DIAGONAL_IN && !valid_diagonal_tenths(value)) {
        return PS_ERR_INVALID;
    }
    settings->values[id].value.integer = value;
    return PS_OK;
}

ps_err_t ps_setting_set_color(ps_settings *settings, ps_setting_id id, uint32_t value) {
    if (settings == NULL || id < 0 || id >= PS_SET_COUNT ||
        settings->values[id].type != PS_SETTING_COLOR || value > 0xFFFFFFu) {
        return PS_ERR_INVALID;
    }
    settings->values[id].value.color = value;
    return PS_OK;
}

ps_err_t ps_setting_set_string(ps_settings *settings, ps_setting_id id, const char *value) {
    size_t length;
    if (settings == NULL || id < 0 || id >= PS_SET_COUNT ||
        SETTINGS[id].type != PS_SETTING_STRING || settings->values[id].type != PS_SETTING_STRING ||
        value == NULL) {
        return PS_ERR_INVALID;
    }
    length = strlen(value);
    if ((length > 0 &&
         (isspace((unsigned char)value[0]) || isspace((unsigned char)value[length - 1]))) ||
        (length >= 2 && value[0] == '"' && value[length - 1] == '"')) {
        return PS_ERR_INVALID;
    }
    {
        const char *text = value;
        for (; *text != '\0'; text++) {
            if ((unsigned char)*text < 0x20u || (unsigned char)*text == 0x7Fu) {
                return PS_ERR_INVALID;
            }
        }
    }
    if (!copy_text(settings->strings[string_index(id)], PS_SETTING_STRING_MAX, value)) {
        return PS_ERR_TOO_LARGE;
    }
    return PS_OK;
}

bool ps_module_enabled(const ps_settings *settings, ps_module_id id) {
    if (settings == NULL || id < 0 || id >= PS_MODULE_COUNT) {
        return false;
    }
    return (settings->modules & (1u << id)) != 0;
}

ps_err_t ps_module_set(ps_settings *settings, ps_module_id id, bool enabled) {
    if (settings == NULL || id < 0 || id >= PS_MODULE_COUNT) {
        return PS_ERR_INVALID;
    }
    if (enabled) {
        settings->modules |= 1u << id;
    } else {
        settings->modules &= ~(1u << id);
    }
    return PS_OK;
}

ps_err_t ps_settings_validate(const ps_settings *settings, char *why, size_t why_cap) {
    size_t index;
    if (settings == NULL) {
        set_error(why, why_cap, "settings are null");
        return PS_ERR_INVALID;
    }
    for (index = 0; index < (size_t)PS_SET_COUNT; index++) {
        const ps_setting_meta *meta = &SETTINGS[index];
        const ps_setting_value *value = &settings->values[index];
        if (value->type != meta->type) {
            set_error(why, why_cap, "setting type mismatch");
            return PS_ERR_INVALID;
        }
        if ((meta->type == PS_SETTING_INT || meta->type == PS_SETTING_DECIMAL) &&
            (value->value.integer < meta->minimum || value->value.integer > meta->maximum)) {
            set_error(why, why_cap, "setting integer out of range");
            return PS_ERR_INVALID;
        }
        if (meta->type == PS_SETTING_DECIMAL && !valid_diagonal_tenths(value->value.integer)) {
            set_error(why, why_cap, "screen diagonal must be 0, 3.5, 4.3, 5.0, or 7.0");
            return PS_ERR_INVALID;
        }
        if (meta->type == PS_SETTING_COLOR && value->value.color > 0xFFFFFFu) {
            set_error(why, why_cap, "setting color out of range");
            return PS_ERR_INVALID;
        }
        if (meta->type == PS_SETTING_STRING) {
            const char *text = settings->strings[string_index(meta->id)];
            if (memchr(text, '\0', PS_SETTING_STRING_MAX) == NULL) {
                set_error(why, why_cap, "setting string is not terminated");
                return PS_ERR_INVALID;
            }
            for (; *text != '\0'; text++) {
                if ((unsigned char)*text < 0x20u || (unsigned char)*text == 0x7Fu) {
                    set_error(why, why_cap, "setting string contains a control character");
                    return PS_ERR_INVALID;
                }
            }
        }
    }
    if (!valid_rotation(settings->values[PS_SET_DISPLAY_ROTATE].value.integer)) {
        set_error(why, why_cap, "display rotation must be 0, 90, 180, or 270");
        return PS_ERR_INVALID;
    }
    if (settings->modules >= (1u << PS_MODULE_COUNT)) {
        set_error(why, why_cap, "module mask has unknown bits");
        return PS_ERR_INVALID;
    }
    return PS_OK;
}
