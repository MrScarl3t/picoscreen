/*
 * Purpose: Checks that switching printers resets owned background requests.
 * Ownership: This test owns its app, local socket pairs, and loopback listeners.
 * Threading: Single-threaded and offline.
 * Lifetime: Every test descriptor and app allocation is released before exit.
 * Related: app/ps_app_session.c, net/ps_http_async.c.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app/ps_app_internal.h"
#include "core/ps_time.h"
#include "ps_test_util.h"
#include "test_app_switch_internal.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

ps_err_t ps_app_session_switch(ps_app *app, const char *url);

static int attach_job(ps_http_async *job) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0)
        return -1;
    close(pair[1]);
    job->fd = pair[0];
    job->state = PS_HTTP_ASYNC_RECEIVING;
    return pair[0];
}

#if PS_TIER_ID >= 3
static void test_refresh_timeout(void) {
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    int fd = attach_job(&app->updates.job);
    PS_CHECK(fd >= 0);
    app->updates.enabled = app->updates.busy = app->updates.refreshing = true;
    int64_t now = ps_now_ms();
    app->updates.job.deadline_ms = now - 1;
    PS_CHECK(ps_app_updates_refreshing(&app->updates));
    PS_CHECK(!ps_app_updates_step(&app->updates, true, false, now, &app->model.updates,
                                  &app->model.power));
    PS_CHECK(!ps_app_updates_refreshing(&app->updates));
    PS_CHECK(ps_app_updates_fd(&app->updates) < 0);
    ps_app_updates_close(&app->updates);
    free(app);
}
#endif

static void test_job_descriptors(void) {
    ps_app *app = calloc(1, sizeof(*app));
    int fds[4];
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    fds[0] = attach_job(&app->files.job);
    fds[1] = attach_job(&app->usb.job);
#if PS_TIER_ID >= 3
    fds[2] = attach_job(&app->spools.job);
    fds[3] = attach_job(&app->updates.job);
#else
    fds[2] = fds[3] = -1;
#endif
    app->model.file_count = 1;
    app->model.current_meta_valid = true;
    app->model.thumbnails = true;
    snprintf(app->model.gcode, sizeof(app->model.gcode), "%s", "G28");
    snprintf(app->model.kinematics, sizeof(app->model.kinematics), "%s", "CoreXY");
    PS_CHECK(ps_app_session_switch(app, "http://127.0.0.1:12345") == PS_OK);
    for (size_t i = 0; i < 4; i++) {
        if (fds[i] >= 0) {
            errno = 0;
            PS_CHECK(fcntl(fds[i], F_GETFD) == -1 && errno == EBADF);
        }
    }
    PS_CHECK(app->files.url.port == 12345 && app->usb.url.port == 12345);
    PS_CHECK(app->model.file_count == 0 && !app->model.current_meta_valid);
    PS_CHECK(app->model.gcode[0] == '\0' && app->model.kinematics[0] == '\0');
    PS_CHECK(app->model.thumbnails);
#if PS_TIER_ID >= 3
    app->model.self_update_status = PS_OK;
    snprintf(app->model.self_update_available_version,
             sizeof(app->model.self_update_available_version), "0.0.2");
    app->model.self_install_can_request = true;
#endif
    PS_CHECK(ps_app_session_switch(app, "http://127.0.0.1:23456") == PS_OK);
    PS_CHECK(app->files.url.port == 23456 && app->usb.url.port == 23456);
#if PS_TIER_ID >= 3
    PS_CHECK(app->spools.url.port == 23456 && app->updates.url.port == 23456);
    PS_CHECK(app->model.self_update_status == ps_app_updates_check_status(&app->updates, NULL));
    PS_CHECK(app->model.self_update_available_version[0] == '\0');
    PS_CHECK(!app->model.self_install_can_request);
#endif
    PS_CHECK(ps_app_session_switch(app, "invalid") != PS_OK);
    PS_CHECK(!app->session_ready && !app->files.enabled && !app->usb.enabled);
    ps_ui_intent_set_sink(NULL, NULL);
    free(app);
}

static void test_failed_targets(void) {
    ps_app *app = calloc(1, sizeof(*app));
    char overlong[sizeof(app->options.url) + 1];
    const char *targets[] = {"", overlong, NULL};
    PS_CHECK(app != NULL);
    if (!app)
        return;
    memset(overlong, 'x', sizeof(overlong) - 1);
    overlong[sizeof(overlong) - 1] = '\0';
    init_app(app);
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        int fds[3];
        PS_CHECK(ps_app_session_switch(app, "http://127.0.0.1:12345") == PS_OK);
        PS_CHECK(ps_ui_intent_control());
        fds[0] = attach_job(&app->seed_job);
        fds[1] = attach_job(&app->files.job);
        fds[2] = attach_job(&app->usb.job);
        PS_CHECK(ps_app_session_switch(app, targets[i]) == PS_ERR_INVALID);
        PS_CHECK(!app->session_ready && !app->files.enabled && !app->usb.enabled);
        PS_CHECK(!ps_ui_intent_control());
        PS_CHECK(app->options.url[0] == '\0');
        for (size_t j = 0; j < sizeof(fds) / sizeof(fds[0]); ++j) {
            errno = 0;
            PS_CHECK(fds[j] >= 0 && fcntl(fds[j], F_GETFD) == -1 && errno == EBADF);
        }
    }
    snprintf(app->options.url, sizeof(app->options.url), "http://127.0.0.1:23456");
    PS_CHECK(ps_app_session_switch(app, app->options.url) == PS_OK);
    PS_CHECK(app->files.url.port == 23456);
    PS_CHECK(ps_app_session_switch(app, "invalid") == PS_ERR_INVALID);
    free(app);
}

int main(void) {
#if PS_TIER_ID >= 3
    test_refresh_timeout();
#endif
    test_job_descriptors();
    test_failed_targets();
    test_loopback_switch();
    return ps_test_report("app_switch");
}
