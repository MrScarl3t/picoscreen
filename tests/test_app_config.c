/*
 * Purpose: Tests startup config reading and cached printer capabilities.
 * Ownership: Owns all streams, temporary paths, and mock discovery data.
 * Threading: Single-threaded; no network connections.
 * Lifetime: Streams and temporary files are removed before the tests return.
 * Related: app/ps_app_cli.h, app/ps_app_caps.h, config/ps_printers.h.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "app/ps_app_caps.h"
#include "app/ps_app_cli.h"
#include "app/ps_app_runtime_internal.h"
#include "config/ps_cfg.h"
#include "config/ps_policy.h"
#include "config/ps_printers.h"
#include "net/ps_moonraker.h"
#include "ps_test_util.h"

static void check_cached_capabilities(ps_app *app, bool history, bool queue) {
    const uint32_t mask = PS_CAP_HISTORY | PS_CAP_JOB_QUEUE;
    const uint32_t want = (history ? PS_CAP_HISTORY : 0u) | (queue ? PS_CAP_JOB_QUEUE : 0u);
    ps_printer_caps_cache caps = {0};
    PS_CHECK(ps_printers_caps(0, &caps));
    PS_CHECK(caps.history == history);
    PS_CHECK(caps.job_queue == queue);
    ps_app_caps_apply_model(app);
    ps_app_caps_seed_session(app);
    PS_CHECK((app->model.caps.flags & mask) == want);
    PS_CHECK((app->session.capabilities.flags & mask) == want);
    PS_CHECK(app->session.server.has_history == history);
    PS_CHECK(app->session.server.has_job_queue == queue);
}

static void test_caps(void) {
    char directory[] = "/tmp/ps-app-caps-XXXXXX";
    char config_path[128];
    char store_path[128];
    const char url[] = "http://127.0.0.1:7125";
    ps_printer_caps_cache caps;
    ps_app *app = calloc(1, sizeof(*app));
    FILE *file;

    PS_CHECK(app != NULL);
    if (app == NULL) {
        return;
    }
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        free(app);
        return;
    }
    snprintf(config_path, sizeof(config_path), "%s/picoscreen.cfg", directory);
    snprintf(store_path, sizeof(store_path), "%s/printers.cfg", directory);
    file = fopen(store_path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        PS_CHECK(fputs("version: 2\nactive: 0\nprinter: Old|127.0.0.1|7125\n"
                       "caps: unknown|unknown|1\n",
                       file) >= 0);
        PS_CHECK(fclose(file) == 0);
    }
    PS_CHECK(ps_printers_init(config_path, url, "Test") == PS_OK);
    check_cached_capabilities(app, false, true);

    for (unsigned combination = 0; combination < 4; ++combination) {
        ps_printer_caps_default(&caps);
        caps.history = (combination & 1u) != 0;
        caps.job_queue = (combination & 2u) != 0;
        PS_CHECK(ps_printers_set_caps(0, &caps) == PS_OK);
        PS_CHECK(ps_printers_init(config_path, url, "Test") == PS_OK);
        check_cached_capabilities(app, caps.history, caps.job_queue);
    }

    app->session_ready = true;
    for (unsigned i = 0; i < 2; ++i) {
        char server_json[128];
        char objects_json[] = "{\"result\":{\"objects\":[\"print_stats\"]}}";
        const char *component = i == 0 ? "history" : "job_queue";
        snprintf(server_json, sizeof(server_json), "{\"result\":{\"components\":[\"%s\"]}}",
                 component);
        PS_CHECK(ps_parse_server_info(server_json, strlen(server_json), &app->session.server) ==
                 PS_OK);
        PS_CHECK(ps_parse_objects_list(objects_json, strlen(objects_json),
                                       &app->session.capabilities) == PS_OK);
        ps_capabilities_apply_server(&app->session.capabilities, &app->session.server);
        PS_CHECK(((app->session.capabilities.flags & PS_CAP_HISTORY) != 0) == (i == 0));
        PS_CHECK(((app->session.capabilities.flags & PS_CAP_JOB_QUEUE) != 0) == (i == 1));
        if (i == 0) {
            PS_CHECK(unlink(store_path) == 0);
            PS_CHECK(mkdir(store_path, 0700) == 0);
            PS_CHECK(!ps_app_caps_persist(app, true));
            PS_CHECK(ps_printers_caps(0, &caps));
            PS_CHECK(caps.history && caps.job_queue);
            PS_CHECK(rmdir(store_path) == 0);
        }
        PS_CHECK(ps_app_caps_persist(app, true));
        PS_CHECK(ps_printers_init(config_path, url, "Test") == PS_OK);
        check_cached_capabilities(app, i == 0, i == 1);
    }
    unlink(store_path);
    rmdir(directory);
    free(app);
}

static const char valid_config[] = "[theme]\nmode: dark\n";

static ssize_t read_prefix_then_error(void *cookie, char *buffer, size_t capacity) {
    size_t *sent = cookie;
    size_t count = sizeof(valid_config) - 1 - *sent;
    if (count == 0) {
        errno = EIO;
        return -1;
    }
    if (count > capacity) {
        count = capacity;
    }
    memcpy(buffer, valid_config + *sent, count);
    *sent += count;
    return (ssize_t)count;
}

static void test_config_read(void) {
    char directory[] = "/tmp/ps-app-config-XXXXXX";
    char config_path[128];
    char *args[] = {"picoscreen", "--config", config_path};
    ps_app_options options;
    size_t sent = 0;
    FILE *file;
    const cookie_io_functions_t callbacks = {.read = read_prefix_then_error};

    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(config_path, sizeof(config_path), "%s/picoscreen.cfg", directory);
    PS_CHECK(ps_app_cli_parse(3, args, &options) == PS_OK);
    PS_CHECK(ps_setting_get_int(&options.settings, PS_SET_THEME_MODE) == 0);

    file = fopencookie(&sent, "r", callbacks);
    PS_CHECK(file != NULL);
    if (file != NULL) {
        PS_CHECK(ps_setting_set_int(&options.settings, PS_SET_THEME_MODE, 1) == PS_OK);
        ps_app_cli_read_config(file, config_path, &options.settings);
        PS_CHECK(sent == sizeof(valid_config) - 1);
        PS_CHECK(ferror(file));
        PS_CHECK(ps_setting_get_int(&options.settings, PS_SET_THEME_MODE) == 1);
        PS_CHECK(fclose(file) == 0);
    }

    file = fopen(config_path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        PS_CHECK(fputs(valid_config, file) >= 0);
        PS_CHECK(fclose(file) == 0);
        PS_CHECK(ps_app_cli_parse(3, args, &options) == PS_OK);
        PS_CHECK(ps_setting_get_int(&options.settings, PS_SET_THEME_MODE) == 2);
    }

    file = fopen(config_path, "ab");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        char padding[1024];
        size_t remaining = PS_CFG_MAX_BYTES - (sizeof(valid_config) - 1);
        memset(padding, '\n', sizeof(padding));
        while (remaining > 0) {
            size_t count = remaining < sizeof(padding) ? remaining : sizeof(padding);
            PS_CHECK(fwrite(padding, 1, count, file) == count);
            remaining -= count;
        }
        PS_CHECK(fflush(file) == 0);
        PS_CHECK(ps_app_cli_parse(3, args, &options) == PS_OK);
        PS_CHECK(ps_setting_get_int(&options.settings, PS_SET_THEME_MODE) == 2);
        PS_CHECK(fputc('\n', file) == '\n');
        PS_CHECK(fclose(file) == 0);
    }
    PS_CHECK(ps_app_cli_parse(3, args, &options) == PS_OK);
    PS_CHECK(ps_setting_get_int(&options.settings, PS_SET_THEME_MODE) == 0);
    unlink(config_path);
    rmdir(directory);
}

#if PS_TIER_ID >= 3
static void test_install_policy_path(void) {
    char path[] = "/tmp/pico-update-policy-XXXXXX";
    static const char allow[] = "[policy]\nallow_updates_ui = true\n";
    int fd = mkstemp(path);
    ps_app_updates *updates = calloc(1, sizeof(*updates));
    ps_app_options options = {.url = "http://127.0.0.1:7125"};
    ps_app_update_offer offer;
    PS_CHECK(fd >= 0);
    PS_CHECK(updates != NULL);
    if (fd < 0 || !updates) {
        if (fd >= 0) {
            close(fd);
            unlink(path);
        }
        free(updates);
        return;
    }
    PS_CHECK(write(fd, allow, sizeof(allow) - 1) == (ssize_t)(sizeof(allow) - 1));
    PS_CHECK(close(fd) == 0);
    ps_settings_defaults(&options.settings);
    updates->check_enabled = true;
    updates->check_status = PS_OK;
    ps_policy_reset();
    PS_CHECK(ps_app_updates_install_offer(updates, &options, &offer) == PS_ERR_READ_ONLY);
    PS_CHECK(setenv("PICOSCREEN_POLICY", path, 1) == 0);
    PS_CHECK(ps_policy_load_default(NULL) == PS_OK);
    PS_CHECK(options.policy_path[0] == '\0');
    PS_CHECK(ps_app_updates_install_offer(updates, &options, &offer) == PS_OK);
    PS_CHECK(strcmp(offer.policy_path, path) == 0);
    PS_CHECK(!offer.policy_optional);
    strcpy(updates->check_release.installed_version, "1.2.3");
    updates->checked_ms = 42;
    PS_CHECK(ps_app_updates_request_check(updates, &options.settings, "unsupported", PS_BUILD_TIER,
                                          100) == PS_ERR_UNSUPPORTED);
    PS_CHECK(updates->checked_ms == 0 && !updates->check_release.installed_version[0]);
    PS_CHECK(ps_app_updates_check_status(updates, NULL) == PS_ERR_UNSUPPORTED);
    updates->check_status = PS_OK;
    PS_CHECK(unlink(path) == 0);
    PS_CHECK(ps_policy_load_default(NULL) == PS_ERR_IO);
    PS_CHECK(ps_app_updates_install_offer(updates, &options, &offer) == PS_ERR_READ_ONLY);
    PS_CHECK(unsetenv("PICOSCREEN_POLICY") == 0);
    PS_CHECK(setenv("PICOSCREEN_PREFIX", path, 1) == 0);
    PS_CHECK(ps_policy_load_default(NULL) == PS_OK);
    if (ps_policy_status_get() == PS_POLICY_STATUS_MISSING) {
        char candidate[PS_POLICY_PATH_MAX];
        snprintf(candidate, sizeof(candidate), "%s/etc/picoscreen/policy.cfg", path);
        PS_CHECK(ps_policy_path()[0] == '\0');
        PS_CHECK(ps_app_updates_install_offer(updates, &options, &offer) == PS_OK);
        PS_CHECK(strcmp(offer.policy_path, candidate) == 0);
        PS_CHECK(offer.policy_optional);
    }
    PS_CHECK(unsetenv("PICOSCREEN_PREFIX") == 0);
    ps_policy_reset();
    free(updates);
}
#endif

static void test_display_ready_full_refresh(void) {
    static uint16_t pixels[64 * 64];
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (app == NULL) {
        return;
    }
    lv_init();
    app->fb.width = app->fb.phys_w = 64;
    app->fb.height = app->fb.phys_h = 64;
    app->fb.stride = 64 * 2;
    app->fb.bpp = 16;
    app->fb.fd = 0; /* Fixture's real-device branch, no fd operations. */
    PS_CHECK(ps_app_display_init(app) == PS_OK);
    if (app->display != NULL) {
        lv_obj_t *screen = lv_display_get_screen_active(app->display);
        lv_obj_set_style_bg_color(screen, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
        lv_refr_now(app->display); /* All initial writes fail: no backing. */
        PS_CHECK(!app->display_ready);
        app->fb.mem = (uint8_t *)pixels;
        lv_obj_t *small = lv_obj_create(screen);
        lv_obj_set_size(small, 4, 4);
        lv_obj_align(small, LV_ALIGN_TOP_LEFT, 0, 0);
        lv_obj_invalidate(small);
        lv_refr_now(app->display); /* Retry must cover even the far corner. */
        PS_CHECK(app->display_ready);
        PS_CHECK(pixels[64 * 64 - 1] == UINT16_MAX);

        app->display_ready = false;
        app->display_frame_retries = 0;
        app->fb.mem = NULL;
        lv_obj_invalidate(screen);
        for (int i = 0; i < 8; ++i)
            lv_refr_now(app->display);
        PS_CHECK(!app->display_ready && !app->display_frame_retry);
        PS_CHECK(app->display_frame_retries == 3);
    }
    lv_deinit();
    ps_app_display_free(app);
    free(app);
}

static void test_update_channel_policy(void) {
    const char policy[] = "[policy]\nallow_update_channel_edit = false\n";
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    ps_settings_defaults(&app->options.settings);
    PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_UPDATE_CHANNEL) == 0);
    PS_CHECK(ps_app_cfg_set(app, "updates.channel", "1"));
    PS_CHECK(ps_policy_parse(policy, sizeof(policy) - 1) == PS_OK);
    PS_CHECK(ps_policy_allow_updates_ui());
    PS_CHECK(ps_policy_setting_locked(PS_SET_UPDATE_CHANNEL));
    PS_CHECK(!ps_app_cfg_set(app, "updates.channel", "2"));
    PS_CHECK(!ps_app_cfg_reset_cb("updates.channel", app));
    PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_UPDATE_CHANNEL) == 1);
    ps_policy_reset();
    free(app);
}

static void test_profile_child_locks(void) {
    const char policy[] = "[policy]\nlock_settings = home.show_graph, features.poll_rate_hz, "
                          "features.camera\n";
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app)
        return;
    ps_settings *settings = &app->options.settings;
    ps_settings_defaults(settings);
    PS_CHECK(ps_setting_set_bool(settings, PS_SET_SHOW_GRAPH, false) == PS_OK);
    PS_CHECK(ps_setting_set_int(settings, PS_SET_POLL_RATE_HZ, 7) == PS_OK);
    PS_CHECK(ps_setting_set_bool(settings, PS_SET_THUMBNAILS, false) == PS_OK);
    app->model.poll_rate_hz = 7;
    PS_CHECK(ps_policy_parse(policy, sizeof(policy) - 1) == PS_OK);
    ps_app_setting_changed(PS_UI_SETTING_PROFILE, 2, app);
    PS_CHECK(app->model.profile == 2);
    PS_CHECK(!app->model.show_graph && !ps_setting_get_bool(settings, PS_SET_SHOW_GRAPH));
    PS_CHECK(app->model.poll_rate_hz == 7 &&
             ps_setting_get_int(settings, PS_SET_POLL_RATE_HZ) == 7);
    PS_CHECK(!ps_module_enabled(settings, PS_MODULE_CAMERA));
    PS_CHECK(app->model.thumbnails && ps_setting_get_bool(settings, PS_SET_THUMBNAILS));
    ps_policy_reset();
    free(app);
}

static void test_config_backup(void) {
    char directory[] = "/tmp/ps-app-backup-XXXXXX";
    char backup[256], previous[256], reset[256], target[128];
    ps_app *app = calloc(1, sizeof(*app));
    PS_CHECK(app != NULL);
    if (!app) {
        return;
    }
    if (!mkdtemp(directory)) {
        PS_CHECK(false);
        free(app);
        return;
    }
    char *config = app->options.config_path;
    size_t config_length = sizeof(app->options.config_path) - 1;
    memset(config, 'a', config_length);
    config[config_length] = '\0';
    memcpy(config, directory, sizeof(directory) - 1);
    config[sizeof(directory) - 1] = '/';
    snprintf(backup, sizeof(backup), "%s.export", config);
    snprintf(previous, sizeof(previous), "%s.pre-restore", config);
    snprintf(reset, sizeof(reset), "%s.pre-reset", config);
    snprintf(target, sizeof(target), "%s/regular.cfg", directory);

    ps_policy_reset();
    ps_settings_defaults(&app->options.settings);
    PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_THEME_MODE, 2) == PS_OK);
    PS_CHECK(ps_app_config_export(app));
    PS_CHECK(rename(backup, target) == 0);
    PS_CHECK(symlink(target, backup) == 0);
    PS_CHECK(!ps_app_config_import(app));
    PS_CHECK(unlink(backup) == 0);
    PS_CHECK(mkfifo(backup, 0600) == 0);
    alarm(5);
    PS_CHECK(!ps_app_config_import(app));
    alarm(0);
    PS_CHECK(unlink(backup) == 0);
    PS_CHECK(rename(target, backup) == 0);
    PS_CHECK(access(previous, F_OK) == -1 && errno == ENOENT);

    static const char policy[] = "[policy]\nlock_settings = features.camera\n";
    PS_CHECK(ps_policy_parse(policy, sizeof(policy) - 1) == PS_OK);
    PS_CHECK(ps_module_set(&app->options.settings, PS_MODULE_CAMERA, true) == PS_OK);
    lv_init();
    PS_CHECK(ps_app_config_reset(app));
    PS_CHECK(access(reset, F_OK) == 0);
    PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_THEME_MODE) == 0);
    PS_CHECK(ps_module_enabled(&app->options.settings, PS_MODULE_CAMERA));
    PS_CHECK(ps_app_config_import(app));
    PS_CHECK(access(previous, F_OK) == 0);
    PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_THEME_MODE) == 2);
    PS_CHECK(ps_module_enabled(&app->options.settings, PS_MODULE_CAMERA));
    lv_deinit();
    ps_policy_reset();

    PS_CHECK(unlink(config) == 0);
    PS_CHECK(unlink(backup) == 0);
    PS_CHECK(unlink(previous) == 0);
    PS_CHECK(unlink(reset) == 0);
    PS_CHECK(rmdir(directory) == 0);
    free(app);
}

int main(void) {
    test_caps();
    test_config_read();
    test_update_channel_policy();
    test_profile_child_locks();
    test_display_ready_full_refresh();
    test_config_backup();
#if PS_TIER_ID >= 3
    test_install_policy_path();
#endif
    return ps_test_report("app_config");
}
