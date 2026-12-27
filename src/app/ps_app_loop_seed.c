/*
 * Purpose: Seeds console, kinematics and calibration from bounded HTTP fetches.
 * Ownership: Drives caller-owned startup request state and session models.
 * Threading: Single poll-loop owner; polling never blocks.
 * Lifetime: Response data is consumed immediately; caller owns request storage.
 * Related: app/ps_app_loop.c, app/ps_app_internal.h.
 */
#include "app/ps_app_internal.h"

#define PS_CONSOLE_STORE_PATH "/server/gcode_store?count=40"
#define PS_CONSOLE_STORE_MS 900
#define PS_CONSOLE_STORE_RETRY_MS 15000
/* Centauri/Cosmos readonly and custom probe paths precede generic printer.cfg;
 * keep order intact until hardware probe unification is scheduled. */
static const struct {
    const char *path;
    bool kinematics;
} k_config_probes[] = {
    {"/server/files/config/klipper-readonly/machine.cfg", true},
    {"/server/files/config/custom/base_settings.cfg", false},
    {"/server/files/config/custom/probe_speed.cfg", false},
    {"/server/files/config/printer.cfg", true},
};

void ps_app_seed_console(ps_app *app, bool live, int64_t now) {
    ps_http_timeouts timeouts;
    if (!live) {
        app->console_seeded = false;
        if (ps_http_async_active(&app->seed_job))
            ps_http_async_abort(&app->seed_job);
        return;
    }
    if (ps_http_async_active(&app->seed_job) && app->seed_owner != PS_SEED_CONSOLE)
        return;
    if (ps_http_async_active(&app->seed_job)) {
        if (!ps_http_async_step(&app->seed_job, &app->startup_resp)) {
            return;
        }
        if (ps_http_async_error(&app->seed_job) == PS_OK && app->startup_resp.body_length > 0) {
            ps_session_seed_gcode_store(&app->session, app->startup_resp.body,
                                        app->startup_resp.body_length);
            app->console_seeded = true;
        } else {
            app->console_retry_ms = now + PS_CONSOLE_STORE_RETRY_MS;
        }
        ps_http_async_abort(&app->seed_job);
        return;
    }
    if (app->console_seeded || now < app->console_retry_ms) {
        return;
    }
    if (app->session.console_count > 0) {
        app->console_seeded = true;
        return;
    }
    ps_http_timeouts_default(&timeouts);
    timeouts.total_ms = PS_CONSOLE_STORE_MS;
    app->seed_owner = PS_SEED_CONSOLE;
    if (ps_http_async_begin(&app->seed_job, &app->session.url, PS_CONSOLE_STORE_PATH,
                            app->session.token, &timeouts) != PS_OK) {
        app->console_retry_ms = now + PS_CONSOLE_STORE_RETRY_MS;
    }
}

bool ps_app_seed_config(ps_app *app, bool live) {
    ps_http_timeouts timeouts;
    if (!live) {
        app->config_probe = 0;
        if (ps_http_async_active(&app->seed_job))
            ps_http_async_abort(&app->seed_job);
        return false;
    }
    if (ps_http_async_active(&app->seed_job)) {
        if (app->seed_owner != PS_SEED_CONFIG ||
            !ps_http_async_step(&app->seed_job, &app->startup_resp)) {
            return false;
        }
        bool updated =
            ps_http_async_error(&app->seed_job) == PS_OK && app->startup_resp.body_length > 0;
        if (updated) {
            if (k_config_probes[app->config_probe].kinematics &&
                app->session.kinematics[0] == '\0') {
                ps_session_set_kinematics(&app->session, app->startup_resp.body,
                                          app->startup_resp.body_length);
            }
            ps_session_apply_calibration_cfg(&app->session, app->startup_resp.body,
                                             app->startup_resp.body_length);
        }
        ps_http_async_abort(&app->seed_job);
        app->config_probe++;
        return updated;
    }
    if (app->config_probe >= sizeof(k_config_probes) / sizeof(k_config_probes[0])) {
        return false;
    }
    if (app->config_probe == 0) {
        ps_session_calibration_reset_cfg(&app->session);
    }
    ps_http_timeouts_default(&timeouts);
    timeouts.total_ms = PS_CONSOLE_STORE_MS;
    app->seed_owner = PS_SEED_CONFIG;
    if (ps_http_async_begin(&app->seed_job, &app->session.url,
                            k_config_probes[app->config_probe].path, app->session.token,
                            &timeouts) != PS_OK) {
        app->config_probe++;
    }
    return false;
}
