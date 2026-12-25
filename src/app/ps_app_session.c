/*
 * Purpose: Opens and live-switches the Moonraker session and wires the UI intent sink.
 * Ownership: Initializes the caller's ps_session; owns no other persistent state.
 * Threading: Runtime thread only; switching shuts down and reopens non-blocking state.
 * Lifetime: Session lives until shutdown here or in ps_app_run cleanup.
 * Related: app/ps_app.c, net/ps_session.h, ui/ps_ui_intent.h.
 */
#include "app/ps_app_internal.h"
#include "app/ps_app_runtime_internal.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "core/ps_time.h"
#include "net/ps_http.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_modal_dryer.h"

bool ps_app_loopback_url(const char *url) {
    return url != NULL &&
           (strncmp(url, "http://127.0.0.1", 16) == 0 ||
            strncmp(url, "http://localhost", 16) == 0 || strncmp(url, "http://[::1]", 12) == 0);
}

static ps_err_t session_sink(const ps_command_intent *intent, void *user_data) {
    ps_app *app = user_data;
    return ps_session_submit_intent(&app->session, intent, ps_now_ms());
}

static ps_err_t session_start(ps_app *app, const char *url) {
    ps_http_timeouts timeouts;
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    int32_t seconds = ps_setting_get_int(&app->options.settings, PS_SET_NETWORK_TIMEOUT);
    ps_http_timeouts_default(&timeouts);
    if (seconds > 0) {
        timeouts.total_ms = (uint32_t)seconds * 1000u;
    }
    ps_session_init(&app->session);
    if (ps_session_configure(&app->session, url, token, &timeouts) != PS_OK) {
        ps_session_shutdown(&app->session);
        return PS_ERR_INVALID;
    }
    ps_session_set_control(&app->session, !app->options.read_only);
    ps_session_set_auto_reconnect(
        &app->session, ps_setting_get_bool(&app->options.settings, PS_SET_AUTO_RECONNECT));
    ps_app_caps_seed_session(app);
    app->session.command_completed = ps_ui_intent_command_completed;
    ps_session_start(&app->session, ps_now_ms());
    app->session_ready = true;
    ps_ui_intent_set_sink(session_sink, app);
    ps_ui_intent_set_control(!app->options.read_only);
    return PS_OK;
}

ps_err_t ps_app_session_open(ps_app *app) {
    return session_start(app, app->options.url);
}

ps_err_t ps_app_session_switch(ps_app *app, const char *url) {
    ps_err_t result;
    char selected_url[sizeof(app->options.url)];
    char usb_mount[sizeof(app->model.usb_mount)];
    bool usb_present;
    bool valid_url;
    if (app == NULL) {
        return PS_ERR_INVALID;
    }
    valid_url = url != NULL && url[0] != '\0' && strlen(url) < sizeof(selected_url);
    /* Copy before resetting state: url may point into app. */
    selected_url[0] = '\0';
    if (valid_url)
        memcpy(selected_url, url, strlen(url) + 1);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_modal_dryer_reset();
    if (app->session_ready) {
        ps_session_shutdown(&app->session);
        app->session_ready = false;
    }
    ps_http_async_abort(&app->seed_job);
    ps_app_files_close(&app->files);
    ps_app_usb_close(&app->usb);
#if PS_TIER_ID >= 3
    ps_app_spools_close(&app->spools);
    ps_app_updates_close(&app->updates);
#endif
#if PS_TIER_ID >= 3
    ps_app_update_flow_close(&app->update_install);
#endif
    /* USB mount state is local and is refreshed only when the mount changes. */
    usb_present = app->model.usb_present;
    memcpy(usb_mount, app->model.usb_mount, sizeof(usb_mount));
    /* Discard printer data while preserving the user's display settings. */
    memset(&app->model, 0, offsetof(ps_ui_model, gcode));
    app->model.usb_present = usb_present;
    memcpy(app->model.usb_mount, usb_mount, sizeof(usb_mount));
    app->model.klippy_state[0] = '\0';
    app->model.klippy_shutdown = false;
    app->model.update_pending = 0;
    app->model.gcode[0] = '\0';
    app->model.kinematics[0] = '\0';
#if PS_TIER_ID >= 3
    ps_spools_init(&app->model.spools);
    ps_updates_init(&app->model.updates);
    ps_power_devices_init(&app->model.power);
#endif
    /* Restore settings-derived model state, especially configured modules. */
    ps_app_model_apply_settings(app);
    app->caps_live = false;
    app->console_seeded = false;
    app->console_retry_ms = 0;
    app->kinematics_seeded = false;
    app->kinematics_path = 0;
    app->kinematics_retry_ms = 0;
    app->calibration_seeded = false;
    app->calibration_path = 0;
    app->calibration_shares_job = false;
    app->calibration_retry_ms = 0;
    app->sequence = UINT64_MAX;
    app->link_seen = PS_LINK_DISCONNECTED;
    app->stale_seen = false;
    app->model.link_state = PS_LINK_DISCONNECTED;
    app->model.link_stale = false;
    ps_ui_temp_history_reset();
    memcpy(app->options.url, selected_url, strlen(selected_url) + 1);
    result = valid_url ? session_start(app, selected_url) : PS_ERR_INVALID;
    ps_app_files_init(&app->files, &app->options, result == PS_OK && !app->bench,
                      &app->startup_resp);
    ps_app_usb_init(&app->usb, &app->options, result == PS_OK && !app->bench, &app->startup_resp);
#if PS_TIER_ID >= 3
    ps_app_spools_init(&app->spools, &app->options, result == PS_OK && !app->bench,
                       &app->startup_resp);
    ps_app_updates_init(&app->updates, &app->options, result == PS_OK && !app->bench,
                        &app->startup_resp);
    ps_app_updates_copy_check_model(&app->updates, &app->model);
    ps_app_install_copy_model(app);
#endif
    if (result != PS_OK) {
        ps_ui_intent_set_sink(NULL, NULL);
        ps_ui_intent_set_control(false);
    }
    app->ui_refresh_pending = true;
    return result;
}
