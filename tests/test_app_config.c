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
#include <unistd.h>

#include "app/ps_app_caps.h"
#include "app/ps_app_cli.h"
#include "app/ps_app_internal.h"
#include "config/ps_cfg.h"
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
        ps_app_caps_persist(app, true);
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

int main(void) {
    test_caps();
    test_config_read();
    return ps_test_report("app_config");
}
