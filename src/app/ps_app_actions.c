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

void ps_app_action_requested(ps_ui_action action, int32_t arg, void *user) {
    ps_app *app = (ps_app *)user;
    if (app == NULL) {
        return;
    }
    if ((action == PS_UI_ACTION_EXPORT_SETTINGS || action == PS_UI_ACTION_IMPORT_SETTINGS ||
         action == PS_UI_ACTION_RESET_SETTINGS) &&
        !ps_policy_allow_config_ui()) {
        return;
    }
    if (action == PS_UI_ACTION_OPEN_SETUP_WIZARD && !ps_policy_allow_wizard()) {
        return;
    }
    if (action == PS_UI_ACTION_PRINTER_SWITCH && !ps_policy_allow_printers_edit()) {
        return;
    }
    switch (action) {
    case PS_UI_ACTION_RECONNECT:
        if (app->session_ready && app->session.started) {
            ps_ui_events_record("Reconnect requested", "Retrying Moonraker connection");
            ps_session_reconnect(&app->session, ps_now_ms());
            app->model.link_state = PS_LINK_DISCONNECTED;
            app->model.link_stale = false;
            app->link_seen = PS_LINK_DISCONNECTED;
            app->stale_seen = false;
            app->ui_refresh_pending = true;
        }
        break;
    case PS_UI_ACTION_EXPORT_SETTINGS:
        if (ps_app_config_export(app)) {
            ps_ui_events_record("Preferences exported", "Settings export saved");
        } else {
            ps_ui_events_record("Export failed", "Settings export could not be saved");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_IMPORT_SETTINGS:
        if (ps_app_config_import(app)) {
            ps_ui_events_record("Preferences restored", "Settings restored from export");
        } else {
            ps_ui_events_record("Restore failed", "Export file missing or invalid");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_RESET_SETTINGS:
        if (ps_app_config_reset(app)) {
            ps_ui_events_record("Preferences reset", "UI preferences restored to defaults");
        } else {
            ps_ui_events_record("Reset failed", "Settings backup could not be saved");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_ACTION_OPEN_SETUP_WIZARD:
        if (!ps_wizard_open()) {
            ps_ui_toast_show("Setup wizard could not be opened.", 2500, false);
        }
        break;
    case PS_UI_ACTION_SAVE_CONFIG:
        (void)ps_app_save_config_now(app);
        break;
    case PS_UI_ACTION_PRINTER_SWITCH: {
        char url[192];
        const ps_printer_profile *profile;
        ps_err_t result;
        if (arg < 0 || (size_t)arg >= ps_printers_count()) {
            ps_ui_toast_show("Printer profile unavailable.", 2500, true);
            break;
        }
        profile = ps_printers_at((size_t)arg);
        if (profile == NULL || !ps_printers_url((size_t)arg, url, sizeof(url)) ||
            strlen(url) >= PS_SETTING_STRING_MAX) {
            ps_ui_toast_show("Printer profile is invalid.", 2500, true);
            break;
        }
        ps_url parsed;
        if (ps_url_parse(url, &parsed) != PS_OK || parsed.tls) {
            ps_ui_toast_show("Printer URL is unsupported.", 2500, true);
            break;
        }
        char previous[PS_SETTING_STRING_MAX];
        snprintf(previous, sizeof(previous), "%s",
                 ps_setting_get_string(&app->options.settings, PS_SET_MOONRAKER_URL));
        if (ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL, url) != PS_OK) {
            ps_ui_toast_show("Printer URL is invalid.", 2500, true);
            break;
        }
        if (!ps_app_save_config_now(app)) {
            (void)ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL, previous);
            ps_app_mark_config_dirty(app);
            ps_ui_toast_show("Printer settings could not be saved.", 2500, true);
            break;
        }
        if (ps_printers_activate((size_t)arg, url, sizeof(url)) != PS_OK) {
            (void)ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL, previous);
            (void)ps_app_save_config_now(app);
            ps_ui_toast_show("Printer profile could not be saved.", 2500, true);
            break;
        }
        result = ps_app_session_switch(app, url);
        ps_app_caps_apply_model(app);
        if (result == PS_OK) {
            ps_ui_events_record("Printer switched", profile->name);
        } else {
            ps_ui_events_record("Printer switch failed", ps_err_name(result));
            ps_ui_toast_show("Moonraker URL is invalid.", 2500, true);
        }
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_ACTION_EJECT_USB:
        if (eject_usb(app)) {
            ps_ui_set_model(&app->model);
            ps_ui_events_record("USB ejected", "Storage can be safely removed");
        } else {
            ps_ui_toast_show("USB could not be ejected.", 2500, true);
        }
        break;
    case PS_UI_ACTION_UPDATE_CHECK:
#if PS_TIER_ID >= 3
        if (ps_policy_allow_updates_ui()) {
            ps_err_t result = ps_app_updates_request_check(&app->updates, &app->options.settings,
                                                           PS_BUILD_ISA, PS_TIER_NAME, ps_now_ms());
            if (result == PS_ERR_UNSUPPORTED) {
                ps_ui_toast_show("Channel downloads are unavailable for this build.", 2400, true);
            } else if (result == PS_ERR_INVALID) {
                ps_ui_toast_show("Check the configured HTTPS manifest URL.", 2400, true);
            }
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
}
