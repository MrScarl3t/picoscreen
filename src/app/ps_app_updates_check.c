/*
 * Purpose: Checks PicoScreen channel releases and derives a verified install offer.
 * Ownership: Mutates the caller's update check state and copies results into models.
 * Threading: Single app poll-loop owner; downloader is driven asynchronously.
 * Lifetime: Check state is owned by ps_app_updates; release data is copied.
 * Related: app/ps_app_updates.c, app/ps_app_self_update.h.
 */
#include "app/ps_app_updates.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"

ps_err_t ps_app_updates_request_check(ps_app_updates *updates, const ps_settings *settings,
                                      const char *isa, const char *tier, int64_t now) {
    if (!updates || !settings) {
        return PS_ERR_INVALID;
    }
    if (!updates->check_enabled || !ps_policy_allow_updates_ui()) {
        return PS_ERR_READ_ONLY;
    }
    if (updates->check) {
        return PS_ERR_BUSY;
    }
    ps_update_channel channel = ps_setting_get_int(settings, PS_SET_UPDATE_CHANNEL);
    const char *url = ps_setting_get_string(settings, PS_SET_UPDATE_MANIFEST_URL);
    updates->check_channel = channel;
    snprintf(updates->check_url, sizeof(updates->check_url), "%s", url);
    updates->check_requested = true;
    updates->check_release = (ps_app_self_update_release){0};
    updates->checked_ms = 0;
    ps_err_t error = ps_app_self_update_begin(&updates->check, channel, url, isa, tier, now);
    updates->check_status = error == PS_OK ? PS_ERR_INCOMPLETE : error;
    ++updates->check_generation;
    return error;
}

bool ps_app_updates_check_step(ps_app_updates *updates, const ps_settings *settings, int64_t now) {
    if (!updates || !settings) {
        return false;
    }
    bool changed = false;
    if (updates->check_requested &&
        (!ps_policy_allow_updates_ui() ||
         (int32_t)updates->check_channel != ps_setting_get_int(settings, PS_SET_UPDATE_CHANNEL) ||
         strcmp(updates->check_url, ps_setting_get_string(settings, PS_SET_UPDATE_MANIFEST_URL)))) {
        updates->check_requested = false;
        updates->check_status = PS_ERR_STALE;
        updates->check_release = (ps_app_self_update_release){0};
        updates->checked_ms = 0;
        ps_app_self_update_invalidate(updates->check);
        changed = true;
    }
    if (updates->check) {
        ps_err_t error = ps_app_self_update_poll(&updates->check, now, &updates->check_release);
        if (error != PS_ERR_INCOMPLETE && updates->check_requested) {
            updates->check_status = error;
            updates->checked_ms = error == PS_OK ? now : 0;
            changed = true;
        }
    }
    return changed;
}

ps_err_t ps_app_updates_check_status(const ps_app_updates *updates,
                                     ps_app_self_update_release *release) {
    if (!updates) {
        return PS_ERR_INVALID;
    }
    if (!ps_policy_allow_updates_ui()) {
        return PS_ERR_READ_ONLY;
    }
    if (release && updates->check_status == PS_OK) {
        *release = updates->check_release;
    }
    return updates->check_status;
}

void ps_app_updates_copy_check_model(const ps_app_updates *updates, ps_ui_model *model) {
    ps_err_t status = ps_app_updates_check_status(updates, NULL);
    model->self_update_status = status;
    memcpy(model->self_update_installed_version, updates->check_release.installed_version,
           sizeof(model->self_update_installed_version));
    memcpy(model->self_update_installed_commit, updates->check_release.installed_commit,
           sizeof(model->self_update_installed_commit));
    if (status == PS_OK) {
        memcpy(model->self_update_available_version, updates->check_release.version,
               sizeof(model->self_update_available_version));
        memcpy(model->self_update_available_commit, updates->check_release.commit,
               sizeof(model->self_update_available_commit));
    } else {
        model->self_update_available_version[0] = '\0';
        model->self_update_available_commit[0] = '\0';
    }
}
ps_err_t ps_app_updates_install_offer(const ps_app_updates *updates, const ps_app_options *options,
                                      ps_app_update_offer *out) {
    if (!updates || !options || !out) {
        return PS_ERR_INVALID;
    }
    bool optional = ps_policy_status_get() == PS_POLICY_STATUS_MISSING;
    const char *policy = optional ? ps_policy_missing_default_path() : ps_policy_path();
    if (options->read_only || !updates->check_enabled || !ps_policy_allow_updates_ui() ||
        (!optional && ps_policy_status_get() != PS_POLICY_STATUS_LOADED) ||
        !ps_app_update_policy_path_valid(policy)) {
        return PS_ERR_READ_ONLY;
    }
    ps_url printer;
    if (ps_url_parse(options->url, &printer) != PS_OK || printer.tls ||
        strcmp(printer.host, "127.0.0.1")) {
        return PS_ERR_UNSUPPORTED;
    }
    int32_t channel = ps_setting_get_int(&options->settings, PS_SET_UPDATE_CHANNEL);
    const char *url = ps_setting_get_string(&options->settings, PS_SET_UPDATE_MANIFEST_URL);
    if (updates->check_status != PS_OK || (int32_t)updates->check_channel != channel ||
        strcmp(updates->check_url, url)) {
        return PS_ERR_STALE;
    }
    *out = (ps_app_update_offer){.release = updates->check_release,
                                 .generation = updates->check_generation,
                                 .checked_ms = updates->checked_ms,
                                 .channel = updates->check_channel,
                                 .port = printer.port,
                                 .policy_optional = optional,
                                 .policy_allowed = true};
    memcpy(out->manifest_url, updates->check_url, sizeof(out->manifest_url));
    memcpy(out->policy_path, policy, strlen(policy) + 1);
    return PS_OK;
}
