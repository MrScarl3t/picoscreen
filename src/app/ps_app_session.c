/*
 * Purpose: Opens the Moonraker session and wires the UI intent sink.
 * Ownership: Initializes the caller's ps_session; no other state.
 * Threading: Called once during startup on the runtime thread.
 * Lifetime: Session lives until ps_session_shutdown in ps_app_run cleanup.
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

ps_err_t ps_app_session_open(ps_app *app) {
    ps_http_timeouts timeouts;
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    int32_t seconds = ps_setting_get_int(&app->options.settings, PS_SET_NETWORK_TIMEOUT);
    ps_http_timeouts_default(&timeouts);
    if (seconds > 0) {
        timeouts.total_ms = (uint32_t)seconds * 1000u;
    }
    ps_session_init(&app->session);
    if (ps_session_configure(&app->session, app->options.url, token, &timeouts) != PS_OK) {
        ps_session_shutdown(&app->session);
        return PS_ERR_INVALID;
    }
    ps_session_set_control(&app->session, !app->options.read_only);
    ps_session_set_auto_reconnect(
        &app->session, ps_setting_get_bool(&app->options.settings, PS_SET_AUTO_RECONNECT));
    ps_session_start(&app->session, ps_now_ms());
    app->session_ready = true;
    ps_ui_intent_set_sink(session_sink, app);
    ps_ui_intent_set_control(!app->options.read_only);
    return PS_OK;
}
