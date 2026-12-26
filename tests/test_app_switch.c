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

#include "app/ps_app_files_internal.h"
#include "app/ps_app_internal.h"
#include "app/ps_app_runtime_internal.h"
#include "config/ps_settings.h"
#include "core/ps_time.h"
#include "net/ps_url.h"
#include "ps_test_util.h"
#include "test_app_switch_internal.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens_ids.h"

ps_err_t ps_app_session_switch(ps_app *app, const char *url);
void ps_app_model_observe_print(ps_app *app);
bool ps_app_model_sync_alerts(ps_ui_model *model);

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

static void test_switch_preserves_modules(void) {
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    PS_CHECK(ps_module_set(&app->options.settings, PS_MODULE_JOB_QUEUE, false) == PS_OK);
    PS_CHECK(ps_module_set(&app->options.settings, PS_MODULE_HISTORY, false) == PS_OK);
    ps_app_model_apply_settings(app);
    PS_CHECK(!ps_ui_module_enabled(&app->model, PS_MODULE_JOB_QUEUE));
    PS_CHECK((app->model.modules & PS_MODULE_CONFIGURED) != 0);
    PS_CHECK(ps_app_session_switch(app, "http://127.0.0.1:12345") == PS_OK);
    PS_CHECK(!ps_ui_module_enabled(&app->model, PS_MODULE_JOB_QUEUE));
    PS_CHECK(!ps_ui_module_enabled(&app->model, PS_MODULE_HISTORY));
    PS_CHECK((app->model.modules & PS_MODULE_CONFIGURED) != 0);
    PS_CHECK(app->model.thumbnails);
    ps_ui_intent_set_sink(NULL, NULL);
    free(app);
}

static void test_poll_timeout_usb_fallback(void) {
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    app->next_usb_poll_ms = 11000;
    PS_CHECK(ps_app_poll_timeout(app, true, 0, 10000) == 1000);
    app->next_usb_poll_ms = 10250;
    PS_CHECK(ps_app_poll_timeout(app, true, 0, 10000) == 250);
    free(app);
}

#if PS_TIER_ID >= 3
static void test_spools_disable_clears_model(void) {
    ps_app *app = calloc(1, sizeof(*app));
    int pair[2];
    char response[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    PS_CHECK(ps_app_session_switch(app, "http://127.0.0.1:12345") == PS_OK);
    app->model.spools.enabled = true;
    app->model.spools.available = true;
    app->model.spools.active_id = 9;
    app->model.spools.spool_count = 1;
    app->model.spools.spools[0].id = 9;
    PS_CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    PS_CHECK(write(pair[1], response, strlen(response)) == (ssize_t)strlen(response));
    app->spools.job.fd = pair[0];
    app->spools.job.state = PS_HTTP_ASYNC_RECEIVING;
    app->spools.job.deadline_ms = ps_now_ms() + 5000;
    app->spools.stage = 0;
    app->spools.busy = true;
    app->spools.enabled = true;
    app->spools.have_status = true;
    PS_CHECK(ps_app_spools_step(&app->spools, true, ps_now_ms(), &app->model.spools));
    PS_CHECK(!app->model.spools.enabled);
    PS_CHECK(app->model.spools.spool_count == 0);
    PS_CHECK(app->model.spools.active_id == 0);
    PS_CHECK(!app->spools.enabled);
    close(pair[1]);
    ps_ui_intent_set_sink(NULL, NULL);
    free(app);
}
#endif

static void fill_two_rows(ps_app *app, const char *long_path) {
    ps_file_entry entry;
    ps_files_clear(&app->files.list);
    memset(&entry, 0, sizeof(entry));
    snprintf(entry.name, sizeof(entry.name), "%s", "A.gcode");
    snprintf(entry.path, sizeof(entry.path), "%s", long_path);
    PS_CHECK(ps_files_add(&app->files.list, &entry) == PS_OK);
    memset(&entry, 0, sizeof(entry));
    snprintf(entry.name, sizeof(entry.name), "%s", "B.gcode");
    snprintf(entry.path, sizeof(entry.path), "%s", "short.gcode");
    PS_CHECK(ps_files_add(&app->files.list, &entry) == PS_OK);
    ps_files_apply(&app->files.list, "", PS_FILE_SORT_NAME);
    app->files.have_list = true;
}

static void test_files_long_path_and_retry(void) {
    char url[64];
    int server = listen_loopback(url, sizeof(url));
    char long_path[120];
    PS_CHECK(server >= 0);
    if (server < 0)
        return;
    memset(long_path, ' ', sizeof(long_path) - 1);
    snprintf(long_path, sizeof(long_path), "%*s.gcode", 100, " ");
    {
        ps_app *app = calloc(1, sizeof(*app));
        PS_CHECK(app != NULL);
        if (app) {
            int64_t now = ps_now_ms();
            init_app(app);
            PS_CHECK(ps_url_parse(url, &app->files.url) == PS_OK);
            app->files.enabled = true;
            app->files.thumbnails = true;
            fill_two_rows(app, long_path);
            PS_CHECK(ps_app_files_start_next_meta(&app->files, now));
            PS_CHECK(app->files.meta_index == 1);
            PS_CHECK(strcmp(app->files.meta_path, "short.gcode") == 0);
            ps_app_files_close(&app->files);
            free(app);
        }
    }
    {
        ps_app *app = calloc(1, sizeof(*app));
        PS_CHECK(app != NULL);
        if (app) {
            int64_t now = ps_now_ms();
            ps_file_entry entry;
            const char *bad_json = "not-json";
            const char *good_json = "{\"result\":{\"estimated_time\":120}}";
            init_app(app);
            PS_CHECK(ps_url_parse(url, &app->files.url) == PS_OK);
            app->files.enabled = true;
            app->files.thumbnails = true;
            ps_files_clear(&app->files.list);
            memset(&entry, 0, sizeof(entry));
            snprintf(entry.name, sizeof(entry.name), "%s", "only.gcode");
            snprintf(entry.path, sizeof(entry.path), "%s", "only.gcode");
            PS_CHECK(ps_files_add(&app->files.list, &entry) == PS_OK);
            ps_files_apply(&app->files.list, "", PS_FILE_SORT_NAME);
            app->files.have_list = true;
            PS_CHECK(ps_app_files_start_next_meta(&app->files, now));
            snprintf(app->startup_resp.body, sizeof(app->startup_resp.body), "%s", bad_json);
            app->startup_resp.body_length = strlen(bad_json);
            PS_CHECK(!ps_app_files_finish_meta(&app->files, now));
            PS_CHECK((app->files.meta_done & 1u) == 0);
            snprintf(app->startup_resp.body, sizeof(app->startup_resp.body), "%s", good_json);
            app->startup_resp.body_length = strlen(good_json);
            PS_CHECK(ps_app_files_finish_meta(&app->files, now));
            PS_CHECK((app->files.meta_done & 1u) != 0);
            PS_CHECK(app->files.list.entries[0].estimated_s == 120);
            ps_app_files_close(&app->files);
            free(app);
        }
    }
    close(server);
}

static void test_files_job_meta_retry_flags(void) {
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    app->model.thumbnails = true;
    app->files.thumbnails = true;
    app->files.enabled = true;
    app->files.meta_index = UINT16_MAX;
    app->files.meta_current = false;
    snprintf(app->files.meta_path, sizeof(app->files.meta_path), "%s", "job.gcode");
    app->model.queue_count = 1;
    snprintf(app->model.queue[0].name, sizeof(app->model.queue[0].name), "%s", "job.gcode");
    app->files.job_meta_done = 1u;
    app->files.kind = PS_APP_FILES_META;
    PS_CHECK(attach_job(&app->files.job) >= 0);
    app->files.job.deadline_ms = ps_now_ms() - 1;
    (void)ps_app_files_step(&app->files, &app->model, true, ps_now_ms());
    PS_CHECK((app->files.job_meta_done & 1u) == 0);
    {
        int64_t now = ps_now_ms();
        app->files.url.host[0] = '\0';
        app->model.active_screen = PS_SCREEN_ID_print;
        ps_print_show_tab(PS_PRINT_TAB_QUEUE);
        app->files.next_list_ms = now + 100000;
        app->files.next_history_ms = now + 100000;
        app->files.next_queue_ms = now + 100000;
        app->files.next_current_ms = now + 100000;
        app->files.next_meta_ms = 0;
        app->files.jobs_visible = false;
        app->files.job_meta_done = 0;
        app->files.current_key[0] = '\0';
        (void)ps_app_files_step(&app->files, &app->model, true, now);
        PS_CHECK((app->files.job_meta_done & 1u) == 0);
        ps_print_show_tab(PS_PRINT_TAB_FILES);
    }
    ps_app_files_close(&app->files);
    free(app);
}

static void test_model_alerts(void) {
    ps_ui_model model;
    memset(&model, 0, sizeof(model));
    model.snap.state = PS_PRINT_ERROR;
    snprintf(model.snap.message, sizeof(model.snap.message), "%s", "Filament runout detected");
    PS_CHECK(ps_app_model_sync_alerts(&model));
    PS_CHECK(model.alert_count == 1);
    PS_CHECK(strstr(model.alerts[0], "runout") != NULL);
    PS_CHECK(!ps_app_model_sync_alerts(&model));
    PS_CHECK(model.alert_count == 1);
    model.klippy_shutdown = true;
    PS_CHECK(ps_app_model_sync_alerts(&model));
    PS_CHECK(model.alert_count == 2);
    PS_CHECK(!ps_app_model_sync_alerts(&model));
    model.snap.state = PS_PRINT_PAUSED;
    snprintf(model.snap.message, sizeof(model.snap.message), "%s", "Heater warning");
    model.klippy_shutdown = false;
    PS_CHECK(ps_app_model_sync_alerts(&model));
    PS_CHECK(model.alert_count == 1);
    PS_CHECK(strstr(model.alerts[0], "warning") != NULL);
    model.snap.state = PS_PRINT_STANDBY;
    model.snap.message[0] = '\0';
    model.maint_carbon_h = 250;
    PS_CHECK(ps_app_model_sync_alerts(&model));
    PS_CHECK(model.alert_count == 1);
    PS_CHECK(strstr(model.alerts[0], "Carbon") != NULL);
    model.maint_carbon_h = 0;
    PS_CHECK(ps_app_model_sync_alerts(&model));
    PS_CHECK(model.alert_count == 0);
}

static void test_maintenance_accumulates_and_resets(void) {
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    app->model.maint_carbon_h = 0;
    app->model.maint_nozzle_h = 0;
    app->model.maint_lube_h = 0;
    PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_MAINT_CARBON_H, 0) == PS_OK);
    PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_MAINT_NOZZLE_H, 0) == PS_OK);
    PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_MAINT_LUBE_H, 0) == PS_OK);
    app->model.snap.state = PS_PRINT_PRINTING;
    ps_app_model_observe_print(app);
    app->model.snap.state = PS_PRINT_COMPLETE;
    app->model.snap.print_duration_s = 7200;
    ps_app_model_observe_print(app);
    PS_CHECK(app->model.maint_carbon_h == 2 && app->model.maint_nozzle_h == 2 &&
             app->model.maint_lube_h == 2);
    PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_MAINT_CARBON_H) == 2);
    app->model.snap.state = PS_PRINT_PRINTING;
    ps_app_model_observe_print(app);
    app->model.snap.state = PS_PRINT_COMPLETE;
    app->model.snap.print_duration_s = 3600;
    ps_app_model_observe_print(app);
    PS_CHECK(app->model.maint_carbon_h == 3);
    PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_MAINT_LUBE_H) == 3);
    for (int32_t which = 0; which < 3; which++)
        ps_app_setting_changed(PS_UI_SETTING_MARK_SERVICED, which, app);
    PS_CHECK(app->model.maint_carbon_h == 0 && app->model.maint_nozzle_h == 0 &&
             app->model.maint_lube_h == 0);
    PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_MAINT_CARBON_H) == 0);
    free(app);
}

static void test_config_network_timeout_live_session(void) {
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    init_app(app);
    app->session_ready = true;
    app->session.timeouts.total_ms = 1234;
    PS_CHECK(ps_app_cfg_set(app, "connection.network_timeout", "12"));
    PS_CHECK(app->model.network_timeout == 12);
    PS_CHECK(app->session.timeouts.total_ms == 12000);
    PS_CHECK(ps_app_cfg_reset_cb("connection.network_timeout", app));
    PS_CHECK(app->model.network_timeout == 5);
    PS_CHECK(app->session.timeouts.total_ms == 5000);
    free(app);
}

static void test_stop_signal_latch_survives_pipe_open(void) {
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    ps_app_request_stop();
    PS_CHECK(ps_app_stop_requested());
    PS_CHECK(ps_app_stop_open_pipe(app));
    PS_CHECK(ps_app_stop_requested());
    ps_app_stop_close_pipe(app);
    PS_CHECK(!ps_app_stop_requested());
    free(app);
}

int main(void) {
#if PS_TIER_ID >= 3
    test_refresh_timeout();
    test_power_poll_404();
    test_spools_disable_clears_model();
#endif
    test_job_descriptors();
    test_failed_targets();
    test_switch_preserves_modules();
    test_poll_timeout_usb_fallback();
    test_files_long_path_and_retry();
    test_files_job_meta_retry_flags();
    test_model_alerts();
    test_maintenance_accumulates_and_resets();
    test_config_network_timeout_live_session();
    test_stop_signal_latch_survives_pipe_open();
    test_loopback_switch();
    return ps_test_report("app_switch");
}
