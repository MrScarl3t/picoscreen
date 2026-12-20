/*
 * Purpose: Seeds console, kinematics and calibration from bounded HTTP fetches.
 * Ownership: Drives caller-owned startup request state and session models.
 * Threading: Single poll-loop owner; polling never blocks.
 * Lifetime: Response data is consumed immediately; caller owns request storage.
 * Related: app/ps_app_loop.c, app/ps_app_internal.h.
 */
#include "app/ps_app_internal.h"

#include <string.h>

#define PS_CONSOLE_STORE_PATH "/server/gcode_store?count=40"
#define PS_CONSOLE_STORE_MS 900
#define PS_CONSOLE_STORE_RETRY_MS 15000
#define PS_KINEMATICS_PATH_COUNT 2
#define PS_CAL_CFG_PATH_COUNT 4

static const char *const k_kinematics_paths[PS_KINEMATICS_PATH_COUNT] = {
    "/server/files/config/klipper-readonly/machine.cfg", "/server/files/config/printer.cfg"};
static const char *const k_calibration_paths[PS_CAL_CFG_PATH_COUNT] = {
    "/server/files/config/klipper-readonly/machine.cfg",
    "/server/files/config/custom/base_settings.cfg", "/server/files/config/custom/probe_speed.cfg",
    "/server/files/config/printer.cfg"};

void ps_app_seed_console(ps_app *app, bool live, int64_t now) {
    ps_http_timeouts timeouts;
    if (!live) {
        app->console_seeded = false;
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

static void kinematics_advance(ps_app *app, int64_t now) {
    app->kinematics_path++;
    if (app->kinematics_path >= PS_KINEMATICS_PATH_COUNT) {
        app->kinematics_path = 0;
        app->kinematics_retry_ms = now + PS_CONSOLE_STORE_RETRY_MS;
    }
}

bool ps_app_seed_kinematics(ps_app *app, bool live, int64_t now) {
    ps_http_timeouts timeouts;
    if (!live) {
        app->kinematics_seeded = false;
        app->kinematics_path = 0;
        ps_http_async_abort(&app->seed_job);
        return false;
    }
    if (ps_http_async_active(&app->seed_job) && app->seed_owner != PS_SEED_KINEMATICS)
        return false;
    if (ps_http_async_active(&app->seed_job)) {
        if (!ps_http_async_step(&app->seed_job, &app->startup_resp)) {
            return false;
        }
        if (ps_http_async_error(&app->seed_job) == PS_OK && app->startup_resp.body_length > 0) {
            ps_session_set_kinematics(&app->session, app->startup_resp.body,
                                      app->startup_resp.body_length);
        }
        ps_http_async_abort(&app->seed_job);
        if (app->session.kinematics[0] != '\0') {
            app->kinematics_seeded = true;
            return true;
        }
        kinematics_advance(app, now);
        return false;
    }
    if (app->kinematics_seeded || app->session.kinematics[0] != '\0' ||
        now < app->kinematics_retry_ms) {
        return false;
    }
    if (app->kinematics_path >= PS_KINEMATICS_PATH_COUNT) {
        app->kinematics_path = 0;
    }
    ps_http_timeouts_default(&timeouts);
    timeouts.total_ms = PS_CONSOLE_STORE_MS;
    app->seed_owner = PS_SEED_KINEMATICS;
    if (ps_http_async_begin(&app->seed_job, &app->session.url,
                            k_kinematics_paths[app->kinematics_path], app->session.token,
                            &timeouts) != PS_OK) {
        kinematics_advance(app, now);
    }
    return false;
}

static void calibration_advance(ps_app *app, int64_t now) {
    const ps_calibration *cal;
    app->calibration_path++;
    if (app->calibration_path < PS_CAL_CFG_PATH_COUNT) {
        return;
    }
    app->calibration_path = 0;
    cal = ps_session_calibration_get(&app->session);
    if (cal != NULL && cal->seen) {
        app->calibration_seeded = true;
        app->calibration_retry_ms = 0;
    } else {
        app->calibration_retry_ms = now + PS_CONSOLE_STORE_RETRY_MS;
    }
}

static bool calibration_finish(ps_app *app, const ps_http_async *job, int64_t now) {
    bool updated = ps_http_async_error(job) == PS_OK && app->startup_resp.body_length > 0;
    if (updated) {
        ps_session_apply_calibration_cfg(&app->session, app->startup_resp.body,
                                         app->startup_resp.body_length);
    }
    calibration_advance(app, now);
    return updated;
}

bool ps_app_seed_calibration(ps_app *app, bool live, int64_t now) {
    ps_http_timeouts timeouts;
    if (!live) {
        app->calibration_seeded = false;
        app->calibration_path = 0;
        ps_http_async_abort(&app->seed_job);
        return false;
    }
    if (ps_http_async_active(&app->seed_job) && app->seed_owner != PS_SEED_CALIBRATION)
        return false;
    if (ps_http_async_active(&app->seed_job)) {
        if (!ps_http_async_step(&app->seed_job, &app->startup_resp)) {
            return false;
        }
        return calibration_finish(app, &app->seed_job, now);
    }
    if (app->calibration_seeded || now < app->calibration_retry_ms) {
        return false;
    }
    if (app->calibration_path >= PS_CAL_CFG_PATH_COUNT) {
        app->calibration_path = 0;
    }
    if (app->calibration_path == 0) {
        ps_session_calibration_reset_cfg(&app->session);
    }
    ps_http_timeouts_default(&timeouts);
    timeouts.total_ms = PS_CONSOLE_STORE_MS;
    app->seed_owner = PS_SEED_CALIBRATION;
    if (ps_http_async_begin(&app->seed_job, &app->session.url,
                            k_calibration_paths[app->calibration_path], app->session.token,
                            &timeouts) != PS_OK) {
        calibration_advance(app, now);
    }
    return false;
}

bool ps_app_seed_config(ps_app *app, bool live, int64_t now) {
    if (!live)
        app->calibration_shares_job = false;

    /* Only join a request at launch, when both readers need this exact path. */
    if (live && !app->calibration_shares_job && !app->calibration_seeded &&
        now >= app->calibration_retry_ms && !ps_http_async_active(&app->seed_job) &&
        !app->kinematics_seeded && app->session.kinematics[0] == '\0' &&
        now >= app->kinematics_retry_ms && app->kinematics_path < PS_KINEMATICS_PATH_COUNT &&
        app->calibration_path < PS_CAL_CFG_PATH_COUNT &&
        strcmp(k_kinematics_paths[app->kinematics_path],
               k_calibration_paths[app->calibration_path]) == 0) {
        app->calibration_shares_job = true;
        if (app->calibration_path == 0)
            ps_session_calibration_reset_cfg(&app->session);
    }

    bool finished = ps_app_seed_kinematics(app, live, now);
    if (app->calibration_shares_job) {
        if (ps_http_async_active(&app->seed_job))
            return false;
        app->calibration_shares_job = false;
        if (finished)
            return calibration_finish(app, &app->seed_job, now);
    }
    return ps_app_seed_calibration(app, live, now) || finished;
}
