/*
 * Purpose: Handles printer, configuration and update actions from UI observers.
 * Ownership: Mutates only caller-owned app state and models.
 * Threading: Single runtime poll-loop and UI owner.
 * Lifetime: App owns the state and callbacks do not retain borrowed pointers.
 * Related: app/ps_app.c, app/ps_app_runtime_internal.h.
 */
#include "app/ps_app_runtime_internal.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "config/ps_printers.h"
#include "core/ps_time.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_wizard.h"
static bool eject_usb(ps_app *app) {
    if (!app->usb_mount.present || app->usb_mount.mount[0] == '\0') {
        return false;
    }
    if (ps_usb_unmount(app->usb_mount.mount) != PS_OK) {
        return false;
    }
    app->usb_mount.present = false;
    app->usb_mount.inserted = false;
    app->usb_mount.mount[0] = '\0';
    app->model.usb_present = false;
    app->model.usb_mount[0] = '\0';
    app->model.usb_file_count = 0;
    memset(app->model.usb_files, 0, sizeof(app->model.usb_files));
    app->ui_refresh_pending = true;
    return true;
}

bool ps_app_action_requested(ps_ui_action action, int32_t arg, void *user) {
    ps_app *app = (ps_app *)user;
    if (app == NULL) {
        return false;
    }
    if ((action == PS_UI_ACTION_EXPORT_SETTINGS || action == PS_UI_ACTION_IMPORT_SETTINGS ||
         action == PS_UI_ACTION_RESET_SETTINGS) &&
        !ps_policy_allow_config_ui()) {
        return false;
    }
    if (action == PS_UI_ACTION_OPEN_SETUP_WIZARD && !ps_policy_allow_wizard()) {
        return false;
    }
    if (action == PS_UI_ACTION_PRINTER_SWITCH && !ps_policy_allow_printers_edit()) {
        return false;
    }
    bool ok = false;
    switch (action) {
    case PS_UI_ACTION_RECONNECT:
        if (app->session_ready && app->session.started) {
            ps_ui_events_record(PS_UI_TR(event_reconnect_requested),
                                PS_UI_TR(event_reconnect_retry));
            ps_session_reconnect(&app->session, ps_now_ms());
            app->model.link_state = PS_LINK_DISCONNECTED;
            app->model.link_stale = false;
            app->link_seen = PS_LINK_DISCONNECTED;
            app->stale_seen = false;
            app->ui_refresh_pending = true;
            ok = true;
        }
        break;
    case PS_UI_ACTION_EXPORT_SETTINGS:
        if (ps_app_config_export(app)) {
            ps_ui_events_record(PS_UI_TR(event_preferences_exported), PS_UI_TR(event_export_saved));
            ok = true;
        } else {
            ps_ui_events_record(PS_UI_TR(event_export_failed),
                                PS_UI_TR(event_export_failed_detail));
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_IMPORT_SETTINGS:
        if (ps_app_config_import(app)) {
            ps_ui_events_record(PS_UI_TR(event_preferences_restored),
                                PS_UI_TR(event_restored_detail));
            ok = true;
        } else {
            ps_ui_events_record(PS_UI_TR(event_restore_failed), PS_UI_TR(event_restore_invalid));
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_RESET_SETTINGS:
        if (ps_app_config_reset(app)) {
            ps_ui_events_record(PS_UI_TR(event_preferences_reset), PS_UI_TR(event_reset_detail));
            ok = true;
        } else {
            ps_ui_events_record(PS_UI_TR(event_reset_failed), PS_UI_TR(event_reset_backup_failed));
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_OPEN_SETUP_WIZARD:
        if (!ps_wizard_open()) {
            ps_ui_toast_show(PS_UI_TR(toast_setup_wizard_failed), 2500, false);
        } else {
            ok = true;
        }
        break;
    case PS_UI_ACTION_SAVE_CONFIG:
        ok = ps_app_save_config_now(app);
        break;
    case PS_UI_ACTION_PRINTER_SWITCH: {
        char url[192];
        const ps_printer_profile *profile;
        ps_err_t result;
        if (arg < 0 || (size_t)arg >= ps_printers_count()) {
            ps_ui_toast_show(PS_UI_TR(toast_profile_unavailable), 2500, true);
            break;
        }
        profile = ps_printers_at((size_t)arg);
        if (profile == NULL || !ps_printers_url((size_t)arg, url, sizeof(url)) ||
            strlen(url) >= PS_SETTING_STRING_MAX) {
            ps_ui_toast_show(PS_UI_TR(toast_profile_invalid), 2500, true);
            break;
        }
        ps_url parsed;
        if (ps_url_parse(url, &parsed) != PS_OK || parsed.tls) {
            ps_ui_toast_show(PS_UI_TR(toast_printer_url_unsupported), 2500, true);
            break;
        }
        char previous[PS_SETTING_STRING_MAX];
        snprintf(previous, sizeof(previous), "%s",
                 ps_setting_get_string(&app->options.settings, PS_SET_MOONRAKER_URL));
        if (ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL, url) != PS_OK) {
            ps_ui_toast_show(PS_UI_TR(toast_printer_url_invalid), 2500, true);
            break;
        }
        if (!ps_app_save_config_now(app)) {
            (void)ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL, previous);
            ps_app_mark_config_dirty(app);
            ps_ui_toast_show(PS_UI_TR(toast_printer_settings_save_failed), 2500, true);
            break;
        }
        if (ps_printers_activate((size_t)arg, url, sizeof(url)) != PS_OK) {
            (void)ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL, previous);
            (void)ps_app_save_config_now(app);
            ps_ui_toast_show(PS_UI_TR(toast_printer_profile_save_failed), 2500, true);
            break;
        }
        result = ps_app_session_switch(app, url);
        ps_app_caps_apply_model(app);
        if (result == PS_OK) {
            ps_ui_events_record(PS_UI_TR(event_printer_switched), profile->name);
            ok = true;
        } else {
            ps_ui_events_record(PS_UI_TR(event_printer_switch_failed), ps_err_name(result));
            ps_ui_toast_show(PS_UI_TR(toast_moonraker_url_invalid), 2500, true);
        }
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_ACTION_EJECT_USB:
        if (eject_usb(app)) {
            ps_ui_set_model(&app->model);
            ps_ui_events_record(PS_UI_TR(event_usb_ejected), PS_UI_TR(event_usb_safe_remove));
            ok = true;
        } else {
            ps_ui_toast_show(PS_UI_TR(toast_usb_eject_failed), 2500, true);
        }
        break;
    case PS_UI_ACTION_UPDATE_CHECK:
#if PS_TIER_ID >= 3
        if (ps_policy_allow_updates_ui()) {
            ps_err_t result = ps_app_updates_request_check(&app->updates, &app->options.settings,
                                                           PS_BUILD_ISA, PS_TIER_NAME, ps_now_ms());
            if (result == PS_ERR_UNSUPPORTED) {
                ps_ui_toast_show(PS_UI_TR(toast_channel_unavailable), 2400, true);
            } else if (result == PS_ERR_INVALID) {
                ps_ui_toast_show(PS_UI_TR(toast_manifest_url), 2400, true);
            }
            ok = result == PS_OK;
            ps_app_updates_copy_check_model(&app->updates, &app->model);
            ps_app_install_copy_model(app);
            app->ui_refresh_pending = true;
        }
#endif
        break;
    case PS_UI_ACTION_INSTALL_PREPARE:
    case PS_UI_ACTION_INSTALL_CONFIRM:
    case PS_UI_ACTION_INSTALL_CONFIRM_UNKNOWN:
    case PS_UI_ACTION_INSTALL_CANCEL:
#if PS_TIER_ID >= 3
        if (ps_app_install_ui_enabled() && ps_policy_allow_updates_ui()) {
            int64_t now = ps_now_ms();
            ps_err_t error;
            if (action == PS_UI_ACTION_INSTALL_PREPARE) {
                error = ps_app_install_prepare(app, now);
            } else if (action == PS_UI_ACTION_INSTALL_CANCEL) {
                error = ps_app_update_flow_cancel(app->update_install, arg) ? PS_OK : PS_ERR_STALE;
            } else {
                error = ps_app_install_confirm(app, arg, now,
                                               action == PS_UI_ACTION_INSTALL_CONFIRM_UNKNOWN);
            }
            ok = error == PS_OK;
            ps_app_install_copy_model(app);
            if (error != PS_OK) {
                app->model.self_install_error = error;
            }
            app->ui_refresh_pending = true;
        }
#endif
        break;
    default:
        break;
    }
    return ok;
}
