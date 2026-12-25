/*
 * Purpose: Exports, restores and resets configuration while preserving OEM restrictions.
 * Ownership: Mutates only caller-owned app state and models.
 * Threading: Single runtime poll-loop and UI owner.
 * Lifetime: App owns the state and callbacks do not retain borrowed pointers.
 * Related: app/ps_app.c, app/ps_app_runtime_internal.h.
 */
#include "app/ps_app_runtime_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config/ps_cfg.h"
#include "config/ps_policy.h"
static bool backup_path(const char *config_path, const char *suffix, char *out, size_t cap) {
    int written;
    if (config_path == NULL || config_path[0] == '\0') {
        return false;
    }
    written = snprintf(out, cap, "%s%s", config_path, suffix);
    return written >= 0 && (size_t)written < cap;
}

static int read_text_file(const char *path, char *buffer, size_t capacity, size_t *length) {
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    size_t used = 0;
    char extra;
    ssize_t got;
    if (fd < 0) {
        return -1;
    }
    struct stat status;
    if (fstat(fd, &status) != 0 || !S_ISREG(status.st_mode)) {
        (void)close(fd);
        return -1;
    }
    while (used < capacity) {
        got = read(fd, buffer + used, capacity - used);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            (void)close(fd);
            return -1;
        }
        if (got == 0) {
            (void)close(fd);
            *length = used;
            return 0;
        }
        used += (size_t)got;
    }
    while ((got = read(fd, &extra, 1)) < 0 && errno == EINTR) {
    }
    (void)close(fd);
    if (got > 0) {
        return -2;
    }
    if (got < 0) {
        return -1;
    }
    *length = used;
    return 0;
}

bool ps_app_config_export(ps_app *app) {
    char path[256];
    if (app == NULL || app->bench || !ps_policy_allow_config_ui() ||
        app->options.config_path[0] == '\0') {
        return false;
    }
    if (!backup_path(app->options.config_path, ".export", path, sizeof(path))) {
        return false;
    }
    if (ps_cfg_save(app->options.config_path, &app->options.settings) != PS_OK) {
        return false;
    }
    app->config_dirty = false;
    app->config_save_due_ms = 0;
    return ps_cfg_save(path, &app->options.settings) == PS_OK;
}

static void preserve_locked_settings(ps_settings *target, const ps_settings *before) {
    for (int32_t id = 0; id < (int32_t)PS_SET_COUNT; id++) {
        const ps_setting_meta *meta = ps_setting_meta_at((ps_setting_id)id);
        if (meta == NULL || !ps_policy_setting_key_allowed(meta->key)) {
            if (before->values[id].type == PS_SETTING_STRING)
                (void)ps_setting_set_string(target, id, ps_setting_get_string(before, id));
            else
                target->values[id] = before->values[id];
        }
    }
    for (ps_module_id id = 0; id < PS_MODULE_COUNT; id++) {
        const ps_module_meta *meta = ps_module_meta_at(id);
        if (meta == NULL || !ps_policy_setting_key_allowed(meta->key))
            (void)ps_module_set(target, id, ps_module_enabled(before, id));
    }
    if (!ps_policy_allow_dev_mode()) {
        (void)ps_setting_set_bool(target, PS_SET_DEV_MODE, false);
    }
}

bool ps_app_config_import(ps_app *app) {
    char *text;
    char path[256];
    char previous[256];
    size_t length = 0;
    ps_settings imported;
    ps_settings before;
    ps_cfg_error error;
    ps_err_t parsed;
    if (app == NULL || app->bench || !ps_policy_allow_config_ui() ||
        app->options.config_path[0] == '\0') {
        return false;
    }
    if (!backup_path(app->options.config_path, ".export", path, sizeof(path))) {
        return false;
    }
    text = malloc(PS_CFG_MAX_BYTES);
    if (text == NULL) {
        return false;
    }
    if (read_text_file(path, text, PS_CFG_MAX_BYTES, &length) != 0 || length == 0) {
        free(text);
        return false;
    }
    parsed = ps_cfg_parse(text, length, &imported, &error);
    free(text);
    if (parsed != PS_OK) {
        return false;
    }
    if (!backup_path(app->options.config_path, ".pre-restore", previous, sizeof(previous))) {
        return false;
    }
    if (ps_cfg_save(previous, &app->options.settings) != PS_OK) {
        return false;
    }
    before = app->options.settings;
    preserve_locked_settings(&imported, &before);
    app->options.settings = imported;
    ps_ui_cfg_reloaded();
    ps_app_apply_settings_effects(app);
    if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
        app->config_dirty = false;
        app->config_save_due_ms = 0;
    } else {
        ps_app_mark_config_dirty(app);
    }
    ps_ui_set_model(&app->model);
    return true;
}

bool ps_app_config_reset(ps_app *app) {
    char path[256];
    ps_settings before;
    if (app == NULL || app->bench || !ps_policy_allow_config_ui() ||
        app->options.config_path[0] == '\0') {
        return false;
    }
    if (!backup_path(app->options.config_path, ".pre-reset", path, sizeof(path))) {
        return false;
    }
    if (ps_cfg_save(path, &app->options.settings) != PS_OK) {
        return false;
    }
    before = app->options.settings;
    ps_settings_defaults(&app->options.settings);
    preserve_locked_settings(&app->options.settings, &before);
    ps_ui_cfg_reloaded();
    ps_app_apply_settings_effects(app);
    if (ps_cfg_save(app->options.config_path, &app->options.settings) == PS_OK) {
        app->config_dirty = false;
        app->config_save_due_ms = 0;
    } else {
        ps_app_mark_config_dirty(app);
    }
    ps_ui_set_model(&app->model);
    return true;
}
