/*
 * Purpose: Opens and live-switches the Moonraker session and wires the UI intent sink.
 * Ownership: Initializes the caller's ps_session; owns no other persistent state.
 * Threading: Runtime thread only; switching shuts down and reopens non-blocking state.
 * Lifetime: Session lives until shutdown here or in ps_app_run cleanup.
 * Related: app/ps_app.c, net/ps_session.h, ui/ps_ui_intent.h.
 */
#include "app/ps_app_internal.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "core/ps_time.h"
#include "net/ps_http.h"
#include "ui/ps_ui_intent.h"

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
    if (app == NULL || url == NULL || url[0] == '\0') {
        return PS_ERR_INVALID;
    }
    if (app->session_ready) {
        ps_session_shutdown(&app->session);
        app->session_ready = false;
    }
    ps_http_async_abort(&app->console_job);
    ps_http_async_abort(&app->kinematics_job);
    ps_http_async_abort(&app->calibration_job);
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
    result = session_start(app, url);
    if (result != PS_OK) {
        ps_ui_intent_set_sink(NULL, NULL);
        ps_ui_intent_set_control(false);
    }
    app->ui_refresh_pending = true;
    return result;
}
