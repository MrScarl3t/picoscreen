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

#include "test_app_config_internal.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "app/ps_app_caps.h"
#include "app/ps_app_cli.h"
#include "app/ps_app_device.h"
#include "app/ps_app_runtime_internal.h"
#include "config/ps_cfg.h"
#include "config/ps_device_cfg.h"
#include "config/ps_policy.h"
#include "config/ps_printers.h"
#include "net/ps_moonraker.h"
#include "ps_test_util.h"

void test_display_ready_full_refresh(void) {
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

void test_update_channel_policy(void) {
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

void test_profile_child_locks(void) {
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

void test_language_config(void) {
    static const char *const legacy[] = {"en", "nl", "de", "fr", "es"};
    static const char *const locales[] = {"en_us", "nl_nl", "de_de", "fr_fr", "es_es"};
    ps_app *app = calloc(1, sizeof(*app));
    char *config = malloc(PS_CFG_MAX_BYTES);
    PS_CHECK(app != NULL && config != NULL);
    if (app && config) {
        ps_settings_defaults(&app->options.settings);
        for (int32_t i = 0; i < 5; i++) {
            PS_CHECK(ps_setting_set_string(&app->options.settings, PS_SET_LANGUAGE, legacy[i]) ==
                     PS_OK);
            ps_app_model_apply_settings(app);
            PS_CHECK(app->model.language == i);
            PS_CHECK(ps_app_settings_display(app, PS_UI_SETTING_LANGUAGE, i));
            PS_CHECK(strcmp(ps_setting_get_string(&app->options.settings, PS_SET_LANGUAGE),
                            locales[i]) == 0);
            size_t length = 0;
            PS_CHECK(ps_cfg_write(&app->options.settings, config, PS_CFG_MAX_BYTES, &length) ==
                     PS_OK);
            ps_settings_defaults(&app->options.settings);
            PS_CHECK(ps_cfg_parse(config, length, &app->options.settings, NULL) == PS_OK);
            ps_app_model_apply_settings(app);
            PS_CHECK(app->model.language == i);
        }
    }
    free(config);
    free(app);
}

static void test_device_diagonal_precedence(void) {
    char directory[] = "/tmp/ps-app-device-XXXXXX";
    char path[256];
    ps_app *app = calloc(1, sizeof(*app));
    ps_device_cfg cfg;
    ps_device_cfg loaded;
    PS_CHECK(app != NULL);
    if (app == NULL) {
        return;
    }
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        free(app);
        return;
    }
    snprintf(path, sizeof(path), "%s/device.cfg", directory);
    ps_device_cfg_defaults(&cfg);
    cfg.screen_diagonal_tenths = 35;
    cfg.native_width = 800;
    cfg.native_height = 480;
    PS_CHECK(ps_device_cfg_save(path, &cfg) == PS_OK);
    PS_CHECK(setenv("PICOSCREEN_DEVICE_CFG", path, 1) == 0);
    ps_settings_defaults(&app->options.settings);
    app->fb.width = 800;
    app->fb.height = 480;
    app->fb.phys_w = 800;
    app->fb.phys_h = 480;
    app->fb.reported_diagonal_tenths = 0;
    (void)ps_app_device_prepare(app);
    PS_CHECK(app->device_cfg.screen_diagonal_tenths == 35);
    ps_app_device_sync(app);
    PS_CHECK(app->device_cfg.screen_diagonal_tenths == 35);
    PS_CHECK(ps_device_cfg_load(&loaded, path) == PS_OK);
    PS_CHECK(loaded.screen_diagonal_tenths == 35);
    PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_SCREEN_DIAGONAL_IN, 50) == PS_OK);
    ps_app_device_sync_settings(app);
    PS_CHECK(app->device_cfg.screen_diagonal_tenths == 50);
    PS_CHECK(ps_device_cfg_load(&loaded, path) == PS_OK);
    PS_CHECK(loaded.screen_diagonal_tenths == 50);
    unsetenv("PICOSCREEN_DEVICE_CFG");
    (void)unlink(path);
    (void)rmdir(directory);
    free(app);
}

void test_config_backup(void) {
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
    {
        static const char surface_policy[] =
            "[policy]\nallow_config_ui = true\nallow_theme_edit = false\n"
            "allow_network_edit = false\nallow_printers_edit = false\n"
            "allow_calibration = false\n";
        PS_CHECK(ps_policy_parse(surface_policy, sizeof(surface_policy) - 1) == PS_OK);
        ps_settings_defaults(&app->options.settings);
        PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_THEME_MODE, 2) == PS_OK);
        PS_CHECK(ps_setting_set_string(&app->options.settings, PS_SET_NET_IFACE, "eth0") == PS_OK);
        PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_TOUCH_MIN_X, 123) == PS_OK);
        PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_ACTIVE_SHEET, 2) == PS_OK);
        PS_CHECK(ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL,
                                       "http://192.0.2.10:7125") == PS_OK);
        PS_CHECK(ps_setting_set_bool(&app->options.settings, PS_SET_SHOW_GRAPH, false) == PS_OK);
        PS_CHECK(ps_app_config_reset(app));
        PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_THEME_MODE) == 2);
        PS_CHECK(strcmp(ps_setting_get_string(&app->options.settings, PS_SET_NET_IFACE), "eth0") ==
                 0);
        PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MIN_X) == 123);
        PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_ACTIVE_SHEET) == 2);
        PS_CHECK(strcmp(ps_setting_get_string(&app->options.settings, PS_SET_MOONRAKER_URL),
                        "http://192.0.2.10:7125") == 0);
        PS_CHECK(ps_setting_get_bool(&app->options.settings, PS_SET_SHOW_GRAPH));
        PS_CHECK(ps_setting_set_bool(&app->options.settings, PS_SET_SHOW_GRAPH, false) == PS_OK);
        PS_CHECK(ps_app_config_export(app));
        PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_THEME_MODE, 1) == PS_OK);
        PS_CHECK(ps_setting_set_string(&app->options.settings, PS_SET_NET_IFACE, "eth1") == PS_OK);
        PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_TOUCH_MIN_X, 456) == PS_OK);
        PS_CHECK(ps_setting_set_int(&app->options.settings, PS_SET_ACTIVE_SHEET, 3) == PS_OK);
        PS_CHECK(ps_setting_set_string(&app->options.settings, PS_SET_MOONRAKER_URL,
                                       "http://192.0.2.11:7125") == PS_OK);
        PS_CHECK(ps_setting_set_bool(&app->options.settings, PS_SET_SHOW_GRAPH, true) == PS_OK);
        PS_CHECK(ps_app_config_import(app));
        PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_THEME_MODE) == 1);
        PS_CHECK(strcmp(ps_setting_get_string(&app->options.settings, PS_SET_NET_IFACE), "eth1") ==
                 0);
        PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_TOUCH_MIN_X) == 456);
        PS_CHECK(ps_setting_get_int(&app->options.settings, PS_SET_ACTIVE_SHEET) == 3);
        PS_CHECK(strcmp(ps_setting_get_string(&app->options.settings, PS_SET_MOONRAKER_URL),
                        "http://192.0.2.11:7125") == 0);
        PS_CHECK(!ps_setting_get_bool(&app->options.settings, PS_SET_SHOW_GRAPH));
    }
    lv_deinit();
    ps_policy_reset();

    PS_CHECK(unlink(config) == 0);
    PS_CHECK(unlink(backup) == 0);
    PS_CHECK(unlink(previous) == 0);
    PS_CHECK(unlink(reset) == 0);
    PS_CHECK(rmdir(directory) == 0);
    free(app);
    test_device_diagonal_precedence();
}
