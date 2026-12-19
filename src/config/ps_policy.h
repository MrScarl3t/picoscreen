/*
 * Purpose: Loads the read-only OEM policy.cfg and answers policy/lock queries.
 * Ownership: Owns one static policy snapshot; callers only borrow const results.
 * Threading: Loaded once before the UI starts; queries are read-only single-thread.
 * Lifetime: Fixed storage; no heap, never creates or writes policy files.
 * Related: config/ps_settings.h, app/ps_app_cli.c, app/ps_app.c, ui/ps_ui.c.
 */
#ifndef PS_POLICY_H
#define PS_POLICY_H

#include <stdbool.h>
#include <stddef.h>

#include "config/ps_settings.h"
#include "core/ps_err.h"

#ifndef PS_OEM_LOCK_DEV
#define PS_OEM_LOCK_DEV 0
#endif

#define PS_POLICY_PATH_MAX 192
#define PS_POLICY_MAX_BYTES 4096
#define PS_POLICY_MAX_LINE 192

typedef enum ps_policy_flag {
    PS_POLICY_ALLOW_DEV_MODE = 0,
    PS_POLICY_ALLOW_CONFIG_UI,
    PS_POLICY_ALLOW_THEME_EDIT,
    PS_POLICY_ALLOW_NETWORK_EDIT,
    PS_POLICY_ALLOW_PRINTERS_EDIT,
    PS_POLICY_ALLOW_UPDATES_UI,
    PS_POLICY_ALLOW_WIZARD,
    PS_POLICY_ALLOW_TERMINAL,
    PS_POLICY_ALLOW_CALIBRATION,
    PS_POLICY_ALLOW_UPDATE_CHANNEL_EDIT,
    PS_POLICY_FLAG_COUNT
} ps_policy_flag;

typedef enum ps_policy_status {
    PS_POLICY_STATUS_DEFAULT = 0,
    PS_POLICY_STATUS_LOADED,
    PS_POLICY_STATUS_MISSING,
    PS_POLICY_STATUS_INVALID,
    PS_POLICY_STATUS_IO_ERROR
} ps_policy_status;

/* Resets all flags to unlocked defaults and clears the loaded path/status. */
void ps_policy_reset(void);
/* Loads an explicit path, or searches defaults when path is NULL/empty. Never writes. */
ps_err_t ps_policy_load(const char *path);
/* Searches PICOSCREEN_POLICY, PICOSCREEN_PREFIX/config hint, then /etc/picoscreen. */
ps_err_t ps_policy_load_default(const char *config_path_hint);
/* Parses in-memory policy text; malformed input resets to safe unlocked defaults. */
ps_err_t ps_policy_parse(const char *text, size_t length);
const char *ps_policy_path(void);
/* Intended default candidate when the default lookup found no policy files. */
const char *ps_policy_missing_default_path(void);
ps_policy_status ps_policy_status_get(void);
bool ps_policy_allow(ps_policy_flag flag);
bool ps_policy_allow_dev_mode(void);
bool ps_policy_allow_config_ui(void);
bool ps_policy_allow_theme_edit(void);
bool ps_policy_allow_network_edit(void);
bool ps_policy_allow_printers_edit(void);
bool ps_policy_allow_updates_ui(void);
bool ps_policy_allow_wizard(void);
bool ps_policy_allow_terminal(void);
bool ps_policy_allow_calibration(void);
bool ps_policy_setting_locked(ps_setting_id id);
bool ps_policy_setting_key_locked(const char *key);
/* Combines lock_settings with the matching allow_* surface policy. */
bool ps_policy_setting_key_allowed(const char *key);

#endif /* PS_POLICY_H */
