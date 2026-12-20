/*
 * Purpose: Parses runtime flags and merges picoscreen.cfg into defaults.
 * Ownership: Fills the caller's options; temporary config text is freed.
 * Threading: Single-threaded, before LVGL or network initialization.
 * Lifetime: Copies all strings; never retains argv or file buffers.
 * Related: app/ps_app_cli.h, config/ps_cfg.h, config/settings.def.
 */
#include "app/ps_app_cli.h"

#include <stdlib.h>
#include <string.h>

#include "config/ps_cfg.h"
#include "layout/ps_layout.h"

static bool copy_text(char *destination, size_t capacity, const char *source) {
    size_t length;
    if (source == NULL) {
        return false;
    }
    length = strlen(source);
    if (length >= capacity) {
        return false;
    }
    memcpy(destination, source, length + 1);
    return true;
}

static bool rotation_valid(int32_t rotation) {
    return rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270;
}

void ps_app_cli_read_config(FILE *file, const char *path, ps_settings *settings) {
    ps_settings parsed;
    ps_cfg_error error;
    char *text;
    size_t got;
    ps_err_t result;
    text = malloc(PS_CFG_MAX_BYTES + 1);
    if (text == NULL) {
        return;
    }
    got = fread(text, 1, PS_CFG_MAX_BYTES + 1, file);
    if (ferror(file)) {
        fprintf(stderr, "picoscreen: could not read %s; retaining settings\n", path);
        free(text);
        return;
    }
    if (got > PS_CFG_MAX_BYTES) {
        fprintf(stderr, "picoscreen: %s exceeds %d bytes; using defaults\n", path,
                PS_CFG_MAX_BYTES);
        free(text);
        return;
    }
    ps_settings_defaults(&parsed);
    ps_cfg_error_clear(&error);
    result = ps_cfg_parse(text, got, &parsed, &error);
    free(text);
    if (result != PS_OK) {
        fprintf(stderr, "picoscreen: %s:%u %s; using defaults\n", path, (unsigned)error.line,
                error.message != NULL ? error.message : "invalid config");
        return;
    }
    *settings = parsed;
}

static void load_config(const char *path, ps_settings *settings) {
    FILE *file = fopen(path, "rb");
    if (file != NULL) {
        ps_app_cli_read_config(file, path, settings);
        fclose(file);
    }
}

static bool parse_rotation(const char *text, int32_t *rotation) {
    char *end = NULL;
    long value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < 0 || value > 270) {
        return false;
    }
    *rotation = (int32_t)value;
    return rotation_valid(*rotation);
}

static bool parse_size(const char *text, int32_t *width, int32_t *height) {
    char *end = NULL;
    long w = strtol(text, &end, 10);
    long h;
    if (end == text || (*end != 'x' && *end != 'X')) {
        return false;
    }
    h = strtol(end + 1, &end, 10);
    if (*end != '\0' || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        return false;
    }
    *width = (int32_t)w;
    *height = (int32_t)h;
    return true;
}

static void set_defaults(ps_app_options *options) {
    memset(options, 0, sizeof(*options));
    memcpy(options->config_path, "picoscreen.cfg", sizeof("picoscreen.cfg"));
    memcpy(options->layout_path, PS_LAYOUT_DEFAULT_PATH, sizeof(PS_LAYOUT_DEFAULT_PATH));
    options->rotation = -1;
    options->width = 800;
    options->height = 480;
    ps_settings_defaults(&options->settings);
}

void ps_app_cli_usage(const char *program) {
    fprintf(stderr,
            "usage: %s [--config PATH] [--layout PATH] [--policy PATH] [--url URL]\n"
            "          [--fb DEV] [--touch DEV] [--rotation 0|90|180|270] [--read-only]\n"
            "          [--headless-bench SECONDS [--size WxH]]\n",
            program);
}

ps_err_t ps_app_cli_parse(int argc, char **argv, ps_app_options *options) {
    bool url_from_cli = false;
    int32_t index;
    if (options == NULL || argc < 0) {
        return PS_ERR_INVALID;
    }
    set_defaults(options);
    for (index = 1; index < argc; index++) {
        if (strcmp(argv[index], "--config") == 0 && index + 1 < argc) {
            if (!copy_text(options->config_path, sizeof(options->config_path), argv[++index])) {
                return PS_ERR_INVALID;
            }
        }
    }
    load_config(options->config_path, &options->settings);
    for (index = 1; index < argc; index++) {
        const char *flag = argv[index];
        const char *value = index + 1 < argc ? argv[index + 1] : NULL;
        if (strcmp(flag, "--help") == 0) {
            options->help = true;
        } else if (strcmp(flag, "--config") == 0 && value != NULL) {
            index++;
        } else if (strcmp(flag, "--layout") == 0 && value != NULL) {
            if (!copy_text(options->layout_path, sizeof(options->layout_path), value)) {
                return PS_ERR_INVALID;
            }
            index++;
        } else if (strcmp(flag, "--policy") == 0 && value != NULL) {
            if (!copy_text(options->policy_path, sizeof(options->policy_path), value)) {
                return PS_ERR_INVALID;
            }
            index++;
        } else if (strcmp(flag, "--url") == 0 && value != NULL) {
            if (!copy_text(options->url, sizeof(options->url), value)) {
                return PS_ERR_INVALID;
            }
            url_from_cli = true;
            index++;
        } else if (strcmp(flag, "--fb") == 0 && value != NULL) {
            if (!copy_text(options->fb_path, sizeof(options->fb_path), value)) {
                return PS_ERR_INVALID;
            }
            index++;
        } else if (strcmp(flag, "--touch") == 0 && value != NULL) {
            if (!copy_text(options->touch_path, sizeof(options->touch_path), value)) {
                return PS_ERR_INVALID;
            }
            index++;
        } else if (strcmp(flag, "--rotation") == 0 && value != NULL) {
            if (!parse_rotation(value, &options->rotation)) {
                fprintf(stderr, "picoscreen: invalid rotation '%s'\n", value);
                return PS_ERR_INVALID;
            }
            options->rotation_explicit = true;
            index++;
        } else if (strcmp(flag, "--read-only") == 0) {
            options->read_only = true;
        } else if (strcmp(flag, "--headless-bench") == 0 && value != NULL) {
            char *end = NULL;
            long seconds = strtol(value, &end, 10);
            if (end == value || *end != '\0' || seconds < 1 || seconds > 3600) {
                fprintf(stderr, "picoscreen: invalid bench duration '%s'\n", value);
                return PS_ERR_INVALID;
            }
            options->bench_seconds = (int32_t)seconds;
            index++;
        } else if (strcmp(flag, "--size") == 0 && value != NULL) {
            if (!parse_size(value, &options->width, &options->height)) {
                fprintf(stderr, "picoscreen: invalid size '%s'\n", value);
                return PS_ERR_INVALID;
            }
            index++;
        } else {
            fprintf(stderr, "picoscreen: unknown argument '%s'\n", flag);
            return PS_ERR_INVALID;
        }
    }
    if (options->fb_path[0] == '\0') {
        const char *env = getenv("PICOSCREEN_FBDEV");
        const char *value = env != NULL && env[0] != '\0'
                                ? env
                                : ps_setting_get_string(&options->settings, PS_SET_FBDEV);
        if (!copy_text(options->fb_path, sizeof(options->fb_path), value)) {
            return PS_ERR_INVALID;
        }
    }
    if (options->touch_path[0] == '\0') {
        const char *env = getenv("PICOSCREEN_TOUCH");
        const char *value = env != NULL && env[0] != '\0'
                                ? env
                                : ps_setting_get_string(&options->settings, PS_SET_TOUCH_DEVICE);
        if (!copy_text(options->touch_path, sizeof(options->touch_path), value)) {
            return PS_ERR_INVALID;
        }
    }
    if (options->rotation < 0) {
        options->rotation = ps_setting_get_int(&options->settings, PS_SET_DISPLAY_ROTATE);
        if (!rotation_valid(options->rotation)) {
            options->rotation = 0;
        }
    }
    if (options->url[0] == '\0' && options->bench_seconds == 0 && !url_from_cli) {
        if (!copy_text(options->url, sizeof(options->url),
                       ps_setting_get_string(&options->settings, PS_SET_MOONRAKER_URL))) {
            return PS_ERR_INVALID;
        }
    }
    return PS_OK;
}
