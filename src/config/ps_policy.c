/*
 * Purpose: Stores the loaded OEM policy snapshot and answers lock/allowed queries.
 * Ownership: Owns static flags/locks/path; parser lives in ps_policy_parse.c.
 * Threading: Loaded once before UI startup; queries are read-only afterwards.
 * Lifetime: Static fixed arrays for the process lifetime; no heap and no writes.
 * Related: config/ps_policy.h, config/ps_policy_internal.h, app/ps_app.c.
 */
#include "config/ps_policy.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config/ps_policy_internal.h"

static ps_policy_state s_state = {.flags = {[PS_POLICY_ALLOW_DEV_MODE] = true,
                                            [PS_POLICY_ALLOW_CONFIG_UI] = true,
                                            [PS_POLICY_ALLOW_THEME_EDIT] = true,
                                            [PS_POLICY_ALLOW_NETWORK_EDIT] = true,
                                            [PS_POLICY_ALLOW_PRINTERS_EDIT] = true,
                                            [PS_POLICY_ALLOW_UPDATES_UI] = true,
                                            [PS_POLICY_ALLOW_WIZARD] = true,
                                            [PS_POLICY_ALLOW_TERMINAL] = true,
                                            [PS_POLICY_ALLOW_CALIBRATION] = true,
                                            [PS_POLICY_ALLOW_UPDATE_CHANNEL_EDIT] = true}};
static char s_path[PS_POLICY_PATH_MAX];
static char s_missing_default_path[PS_POLICY_PATH_MAX];
static ps_policy_status s_status = PS_POLICY_STATUS_DEFAULT;

void ps_policy_state_defaults(ps_policy_state *state) {
    memset(state, 0, sizeof(*state));
    for (size_t i = 0; i < PS_POLICY_FLAG_COUNT; i++)
        state->flags[i] = true;
}

static void reset_common(void) {
    ps_policy_state_defaults(&s_state);
    s_path[0] = '\0';
    s_missing_default_path[0] = '\0';
    s_status = PS_POLICY_STATUS_DEFAULT;
}

void ps_policy_reset(void) {
    reset_common();
}

static bool copy_path(char *destination, size_t capacity, const char *source) {
    size_t length;
    if (source == NULL)
        return false;
    length = strlen(source);
    if (length == 0 || length >= capacity)
        return false;
    memcpy(destination, source, length + 1);
    return true;
}

ps_setting_id ps_policy_resolve_token(const char *token) {
    const char *dot = token != NULL ? strchr(token, '.') : NULL;
    if (token == NULL || token[0] == '\0')
        return PS_SET_COUNT;
    if (dot != NULL) {
        char section[24];
        size_t section_len = (size_t)(dot - token);
        if (section_len == 0 || section_len >= sizeof(section))
            return PS_SET_COUNT;
        if (strlen(dot + 1) == 0 || strlen(dot + 1) >= PS_SETTING_KEY_MAX)
            return PS_SET_COUNT;
        memcpy(section, token, section_len);
        section[section_len] = '\0';
        return ps_setting_find(section, dot + 1);
    }
    for (int32_t id = 0; id < (int32_t)PS_SET_COUNT; id++) {
        const ps_setting_meta *meta = ps_setting_meta_at((ps_setting_id)id);
        if (meta == NULL)
            continue;
        if (strcmp(meta->key, token) == 0 ||
            (meta->alias[0] != '\0' && strcmp(meta->alias, token) == 0))
            return meta->id;
    }
    return PS_SET_COUNT;
}

ps_err_t ps_policy_parse(const char *text, size_t length) {
    ps_policy_state parsed;
    ps_err_t result;
    if (length > PS_POLICY_MAX_BYTES)
        result = PS_ERR_TOO_LARGE;
    else
        result = ps_policy_parse_text(&parsed, text, length);
    if (result != PS_OK) {
        reset_common();
        s_status = PS_POLICY_STATUS_INVALID;
        return result;
    }
    s_state = parsed;
    s_path[0] = '\0';
    s_missing_default_path[0] = '\0';
    s_status = PS_POLICY_STATUS_LOADED;
    return PS_OK;
}

static ps_err_t load_text_file(const char *path) {
    ps_policy_state parsed;
    ps_policy_status status = PS_POLICY_STATUS_INVALID;
    ps_err_t result = ps_policy_read_file(path, &parsed, &status);
    reset_common();
    if (result == PS_OK && status == PS_POLICY_STATUS_LOADED)
        s_state = parsed;
    (void)copy_path(s_path, sizeof(s_path), path);
    s_status = status;
    return result;
}

static void prefix_from_hint(const char *hint, char *prefix, size_t cap) {
    const char *marker;
    size_t len;
    prefix[0] = '\0';
    if (hint == NULL || hint[0] == '\0')
        return;
    marker = strstr(hint, "/etc/picoscreen/");
    if (marker != NULL && marker > hint) {
        len = (size_t)(marker - hint);
    } else {
        marker = strstr(hint, "/var/.picoscreen.cfg");
        if (marker == NULL || marker <= hint)
            return;
        len = (size_t)(marker - hint);
    }
    if (len >= cap)
        return;
    memcpy(prefix, hint, len);
    prefix[len] = '\0';
}

ps_err_t ps_policy_load_default(const char *config_path_hint) {
    static const char global[] = "/etc/picoscreen/policy.cfg";
    const char *env = getenv("PICOSCREEN_POLICY");
    char prefix[PS_POLICY_PATH_MAX];
    char candidate[PS_POLICY_PATH_MAX] = "";
    bool missing_confirmed = true;
    int written;
    if (env != NULL && env[0] != '\0')
        return load_text_file(env);
    env = getenv("PICOSCREEN_PREFIX");
    if (env != NULL && env[0] != '\0') {
        if (!copy_path(prefix, sizeof(prefix), env)) {
            prefix[0] = '\0';
            missing_confirmed = false;
        }
    } else {
        prefix_from_hint(config_path_hint, prefix, sizeof(prefix));
    }
    if (prefix[0] != '\0') {
        written = snprintf(candidate, sizeof(candidate), "%s/etc/picoscreen/policy.cfg", prefix);
        if (written <= 0 || (size_t)written >= sizeof(candidate)) {
            missing_confirmed = false;
        } else {
            if (access(candidate, F_OK) == 0)
                return load_text_file(candidate);
            missing_confirmed = errno == ENOENT;
        }
    }
    if (access(global, F_OK) == 0)
        return load_text_file(global);
    missing_confirmed = missing_confirmed && errno == ENOENT;
    reset_common();
    s_status = PS_POLICY_STATUS_MISSING;
    if (missing_confirmed)
        (void)copy_path(s_missing_default_path, sizeof(s_missing_default_path),
                        candidate[0] ? candidate : global);
    return PS_OK;
}

ps_err_t ps_policy_load(const char *path) {
    if (path == NULL || path[0] == '\0')
        return ps_policy_load_default(NULL);
    return load_text_file(path);
}

const char *ps_policy_path(void) {
    return s_path;
}

const char *ps_policy_missing_default_path(void) {
    return s_missing_default_path;
}

ps_policy_status ps_policy_status_get(void) {
    return s_status;
}

bool ps_policy_allow(ps_policy_flag flag) {
    if (flag < 0 || flag >= PS_POLICY_FLAG_COUNT)
        return false;
    if (flag == PS_POLICY_ALLOW_DEV_MODE && PS_OEM_LOCK_DEV)
        return false;
    return s_state.flags[flag];
}

#define PS_POLICY_GETTER(name, flag)  \
    bool ps_policy_##name(void) {     \
        return ps_policy_allow(flag); \
    }
PS_POLICY_GETTER(allow_dev_mode, PS_POLICY_ALLOW_DEV_MODE)
PS_POLICY_GETTER(allow_config_ui, PS_POLICY_ALLOW_CONFIG_UI)
PS_POLICY_GETTER(allow_theme_edit, PS_POLICY_ALLOW_THEME_EDIT)
PS_POLICY_GETTER(allow_network_edit, PS_POLICY_ALLOW_NETWORK_EDIT)
PS_POLICY_GETTER(allow_printers_edit, PS_POLICY_ALLOW_PRINTERS_EDIT)
PS_POLICY_GETTER(allow_updates_ui, PS_POLICY_ALLOW_UPDATES_UI)
PS_POLICY_GETTER(allow_wizard, PS_POLICY_ALLOW_WIZARD)
PS_POLICY_GETTER(allow_terminal, PS_POLICY_ALLOW_TERMINAL)
PS_POLICY_GETTER(allow_calibration, PS_POLICY_ALLOW_CALIBRATION)
#undef PS_POLICY_GETTER

bool ps_policy_setting_locked(ps_setting_id id) {
    if (id < 0 || id >= PS_SET_COUNT)
        return false;
    return s_state.locked[id] ||
           (id == PS_SET_UPDATE_CHANNEL && !ps_policy_allow(PS_POLICY_ALLOW_UPDATE_CHANNEL_EDIT));
}

bool ps_policy_setting_key_locked(const char *key) {
    ps_setting_id id;
    if (key == NULL)
        return false;
    id = ps_policy_resolve_token(key);
    if (id >= PS_SET_COUNT)
        return false;
    if (id == PS_SET_DEV_MODE && PS_OEM_LOCK_DEV)
        return true;
    return ps_policy_setting_locked(id);
}

static bool calibration_feature_key(const ps_setting_meta *meta) {
    static const char *const names[] = {
        "active_sheet",   "sheet_offset_0",      "sheet_offset_1",    "sheet_offset_2",
        "sheet_offset_3", "mpc_fan_breakpoints", "mpc_ambient_sensor"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (strcmp(meta->key, names[i]) == 0)
            return true;
    return false;
}

bool ps_policy_setting_key_allowed(const char *key) {
    ps_setting_id id;
    const ps_setting_meta *meta;
    if (key == NULL)
        return false;
    id = ps_policy_resolve_token(key);
    if (id >= PS_SET_COUNT)
        return true;
    if (ps_policy_setting_locked(id))
        return false;
    meta = ps_setting_meta_at(id);
    if (meta == NULL)
        return true;
    if (id == PS_SET_DEV_MODE)
        return ps_policy_allow_dev_mode();
    if (strcmp(meta->section, "theme") == 0)
        return ps_policy_allow_theme_edit();
    if (strcmp(meta->section, "network") == 0)
        return ps_policy_allow_network_edit();
    if (strcmp(meta->section, "touch") == 0)
        return ps_policy_allow_calibration();
    if (strcmp(meta->section, "connection") == 0 && strcmp(meta->key, "moonraker_url") == 0)
        return ps_policy_allow_printers_edit();
    if (strcmp(meta->section, "features") == 0 && calibration_feature_key(meta))
        return ps_policy_allow_calibration();
    return true;
}
