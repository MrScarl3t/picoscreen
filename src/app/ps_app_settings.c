/*
 * Purpose: Enforces UI settings policy and dispatches preference and maintenance changes.
 * Ownership: Mutates only caller-owned app state and models.
 * Threading: Single runtime poll-loop and UI owner.
 * Lifetime: App owns the state and callbacks do not retain borrowed pointers.
 * Related: app/ps_app.c, app/ps_app_runtime_internal.h.
 */
#include "app/ps_app_runtime_internal.h"

#include "config/ps_policy.h"
#include "core/ps_time.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_policy.h"
void ps_app_setting_changed(ps_ui_setting_kind kind, int32_t value, void *user) {
    ps_app *app = (ps_app *)user;
    const char *policy_key = ps_ui_setting_policy_key(kind);
    if (app == NULL || (policy_key != NULL && !ps_policy_setting_key_allowed(policy_key))) {
        return;
    }
    if (kind == PS_UI_SETTING_DEV_MODE && !ps_policy_allow_dev_mode()) {
        return;
    }
    if ((kind == PS_UI_SETTING_EXPORT_CONFIG || kind == PS_UI_SETTING_RESTORE_CONFIG ||
         kind == PS_UI_SETTING_RESET_CONFIG) &&
        !ps_policy_allow_config_ui()) {
        return;
    }
    if (kind == PS_UI_SETTING_MARK_SERVICED) {
        int32_t which = value < 0 ? 0 : (value > 2 ? 2 : value);
        const char *key = which == 0   ? "maintenance.carbon_filter_hours"
                          : which == 1 ? "maintenance.nozzle_inspection_hours"
                                       : "maintenance.motion_lubrication_hours";
        if (!ps_policy_setting_key_allowed(key)) {
            return;
        }
    }
    if (ps_app_settings_display(app, kind, value) || ps_app_settings_profile(app, kind, value)) {
        return;
    }
    switch (kind) {
    case PS_UI_SETTING_RETRY_DELAY: {
        int32_t seconds = ps_app_clamp_i32(value, 1, 120);
        if (ps_setting_set_int(&app->options.settings, PS_SET_NETWORK_TIMEOUT, seconds) != PS_OK) {
            return;
        }
        app->model.network_timeout = seconds;
        if (app->session_ready) {
            app->session.timeouts.total_ms = (uint32_t)seconds * 1000u;
        }
        ps_app_mark_config_dirty(app);
        break;
    }
    case PS_UI_SETTING_USB_REFRESH:
        app->next_usb_poll_ms = 0;
        app->usb.next_list_ms = 0;
        break;
    case PS_UI_SETTING_RECONNECT: {
        if (!app->session_ready || !app->session.started) {
            break;
        }
        ps_ui_events_record("Reconnect requested", "Retrying Moonraker connection");
        ps_session_reconnect(&app->session, ps_now_ms());
        app->model.link_state = PS_LINK_DISCONNECTED;
        app->model.link_stale = false;
        app->link_seen = PS_LINK_DISCONNECTED;
        app->stale_seen = false;
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_MARK_SERVICED: {
        int32_t which = ps_app_clamp_i32(value, 0, 2);
        ps_setting_id id;
        const char *detail;
        int32_t *field;
        if (which == 0) {
            id = PS_SET_MAINT_CARBON_H;
            detail = "Carbon filter serviced";
            field = &app->model.maint_carbon_h;
        } else if (which == 1) {
            id = PS_SET_MAINT_NOZZLE_H;
            detail = "Nozzle inspection serviced";
            field = &app->model.maint_nozzle_h;
        } else {
            id = PS_SET_MAINT_LUBE_H;
            detail = "Motion lubrication serviced";
            field = &app->model.maint_lube_h;
        }
        (void)ps_setting_set_int(&app->options.settings, id, 0);
        *field = 0;
        ps_ui_events_record("Maintenance", detail);
        (void)ps_app_save_config_now(app);
        app->ui_refresh_pending = true;
        break;
    }
    case PS_UI_SETTING_ACK_EVENTS:
        ps_ui_events_acknowledge_all();
        app->ui_refresh_pending = true;
        break;
    case PS_UI_SETTING_EXPORT_CONFIG:
        if (ps_app_config_export(app)) {
            ps_ui_events_record("Preferences exported", "Settings export saved");
        } else {
            ps_ui_events_record("Export failed", "Settings export could not be saved");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_SETTING_RESTORE_CONFIG:
        if (ps_app_config_import(app)) {
            ps_ui_events_record("Preferences restored", "Settings restored from export");
        } else {
            ps_ui_events_record("Restore failed", "Export file missing or invalid");
        }
        app->ui_refresh_pending = true;
        break;
    case PS_UI_SETTING_RESET_CONFIG:
        if (ps_app_config_reset(app)) {
            ps_ui_events_record("Preferences reset", "UI preferences restored to defaults");
        } else {
            ps_ui_events_record("Reset failed", "Settings backup could not be saved");
        }
        app->ui_refresh_pending = true;
        break;
    default:
        break;
    }
}
