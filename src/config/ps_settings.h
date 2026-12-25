/*
 * Purpose: Owns the fixed settings registry, defaults, typed access, and validation.
 * Ownership: Settings structs are caller-owned; registry strings are static.
 * Threading: Values are not synchronized; one owner mutates a settings instance.
 * Lifetime: No heap; all values live inside the caller's ps_settings storage.
 * Related: config/settings.def, config/ps_cfg.h.
 */
#ifndef PS_SETTINGS_H
#define PS_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config/ps_command_usage.h"
#include "core/ps_err.h"

#include "config/settings.def"

#define PS_SETTING_STRING_MAX 64
#define PS_SETTING_KEY_MAX 40

typedef enum ps_setting_type {
    PS_SETTING_BOOL = 0,
    PS_SETTING_INT = 1,
    PS_SETTING_STRING = 2,
    PS_SETTING_COLOR = 3,
    PS_SETTING_DECIMAL = 4
} ps_setting_type;

typedef enum ps_setting_id {
#define X(id, key, type, def, min, max, section, alias) PS_SET_##id,
    PS_SETTINGS(X)
#undef X
        PS_SET_COUNT
} ps_setting_id;

typedef enum ps_module_id {
#define X(id, key, section, def) PS_MODULE_##id,
    PS_MODULES(X)
#undef X
        PS_MODULE_COUNT
} ps_module_id;

/* UI model sentinel distinguishes explicit all-off settings from legacy mock models. */
#define PS_MODULE_CONFIGURED (1u << PS_MODULE_COUNT)

typedef union ps_setting_storage {
    bool boolean;
    int32_t integer;
    uint32_t color;
} ps_setting_storage;

typedef struct ps_setting_value {
    ps_setting_type type;
    ps_setting_storage value;
} ps_setting_value;

/* Count string slots from the same registry that defines the setting IDs. */
#define X(id, key, type, def, min, max, section, alias) +(type == PS_SETTING_STRING)
enum { PS_SETTING_STRING_COUNT = 0 PS_SETTINGS(X) };
#undef X

typedef struct ps_settings {
    ps_setting_value values[PS_SET_COUNT];
    char strings[PS_SETTING_STRING_COUNT][PS_SETTING_STRING_MAX];
    uint32_t modules;
    ps_command_usage command_usage;
} ps_settings;

typedef enum ps_setting_status {
    PS_SETTING_STATUS_SUPPORTED = 0,
    PS_SETTING_STATUS_UI_ONLY,
    PS_SETTING_STATUS_DISABLED,
    PS_SETTING_STATUS_COUNT
} ps_setting_status;

typedef struct ps_setting_meta {
    ps_setting_id id;
    const char *key;
    ps_setting_type type;
    const char *default_text;
    int32_t minimum;
    int32_t maximum;
    const char *section;
    const char *alias;
} ps_setting_meta;

typedef struct ps_module_meta {
    ps_module_id id;
    const char *key;
    const char *section;
    bool default_enabled;
} ps_module_meta;

void ps_settings_defaults(ps_settings *settings);
const ps_setting_meta *ps_setting_meta_at(ps_setting_id id);
ps_setting_status ps_setting_status_at(ps_setting_id id);
const ps_module_meta *ps_module_meta_at(ps_module_id id);
ps_setting_id ps_setting_find(const char *section, const char *key);
ps_module_id ps_module_find(const char *section, const char *key);

bool ps_setting_get_bool(const ps_settings *settings, ps_setting_id id);
int32_t ps_setting_get_int(const ps_settings *settings, ps_setting_id id);
uint32_t ps_setting_get_color(const ps_settings *settings, ps_setting_id id);
const char *ps_setting_get_string(const ps_settings *settings, ps_setting_id id);

ps_err_t ps_setting_set_bool(ps_settings *settings, ps_setting_id id, bool value);
ps_err_t ps_setting_set_int(ps_settings *settings, ps_setting_id id, int32_t value);
ps_err_t ps_setting_set_color(ps_settings *settings, ps_setting_id id, uint32_t value);
ps_err_t ps_setting_set_string(ps_settings *settings, ps_setting_id id, const char *value);
ps_err_t ps_setting_parse_text(ps_settings *settings, ps_setting_id id, const char *text, char *why,
                               size_t why_cap);

bool ps_module_enabled(const ps_settings *settings, ps_module_id id);
ps_err_t ps_module_set(ps_settings *settings, ps_module_id id, bool enabled);
ps_err_t ps_settings_validate(const ps_settings *settings, char *why, size_t why_cap);

#endif
