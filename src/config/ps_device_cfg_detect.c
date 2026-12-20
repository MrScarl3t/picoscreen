/*
 * Purpose: Read-only hardware detection from sysfs/proc with a test board-id override.
 * Ownership: Writes only into the caller's ps_device_cfg; never mutates system files.
 * Threading: Single-shot at startup; no shared mutable state.
 * Lifetime: Fixed stack buffers; no heap allocation.
 * Related: config/ps_device_cfg.h, platform/ps_evdev.h, platform/ps_backlight.h.
 */
#include "config/ps_device_cfg.h"

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define PS_DETECT_BITS(max) (((max) / (int)(8 * sizeof(unsigned long))) + 1)

static bool bit_set(const unsigned long *bits, int bit) {
    return (bits[bit / (int)(8 * sizeof(unsigned long))] &
            (1UL << (bit % (int)(8 * sizeof(unsigned long))))) != 0;
}

static bool read_text(const char *path, char *out, size_t cap) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    ssize_t got;
    size_t length;
    if (fd < 0) {
        return false;
    }
    got = read(fd, out, cap - 1u);
    (void)close(fd);
    if (got <= 0) {
        return false;
    }
    length = (size_t)got;
    for (size_t i = 0; i < length; i++) {
        if (out[i] == '\0') {
            length = i;
            break;
        }
    }
    while (length > 0 && isspace((unsigned char)out[length - 1u])) {
        length--;
    }
    out[length] = '\0';
    return true;
}

static bool contains_ci(const char *text, const char *needle) {
    size_t length = strlen(needle);
    for (; *text != '\0'; text++) {
        size_t i;
        for (i = 0; i < length; i++) {
            if (text[i] == '\0' ||
                tolower((unsigned char)text[i]) != tolower((unsigned char)needle[i])) {
                break;
            }
        }
        if (i == length) {
            return true;
        }
    }
    return false;
}

static void copy_clean(char *out, size_t cap, const char *text) {
    size_t used = 0;
    if (out == NULL || cap == 0) {
        return;
    }
    out[0] = '\0';
    if (text == NULL) {
        return;
    }
    for (; *text != '\0' && used + 1u < cap; text++) {
        unsigned char ch = (unsigned char)*text;
        if (ch >= 0x20u && ch < 0x7fu) {
            out[used++] = (char)ch;
        }
    }
    out[used] = '\0';
}

static bool touch_capable(int fd) {
    unsigned long ev[PS_DETECT_BITS(EV_MAX)] = {0};
    unsigned long abs[PS_DETECT_BITS(ABS_MAX)] = {0};
    unsigned long key[PS_DETECT_BITS(KEY_MAX)] = {0};
    bool single;
    bool multi;
    if (ioctl(fd, EVIOCGBIT(0, sizeof(ev)), ev) < 0 || !bit_set(ev, EV_ABS) ||
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs) < 0) {
        return false;
    }
    single = bit_set(abs, ABS_X) && bit_set(abs, ABS_Y);
    multi = bit_set(abs, ABS_MT_POSITION_X) && bit_set(abs, ABS_MT_POSITION_Y);
    if (!single && !multi) {
        return false;
    }
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key)), key) < 0) {
        return false;
    }
    return bit_set(key, BTN_TOUCH) || bit_set(abs, ABS_MT_TRACKING_ID);
}

static void detect_evdev(ps_device_cfg *cfg) {
    int32_t index;
    for (index = 0; index < 32; index++) {
        char path[64];
        int fd;
        (void)snprintf(path, sizeof(path), "/dev/input/event%d", (int)index);
        fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        if (touch_capable(fd)) {
            (void)close(fd);
            (void)snprintf(cfg->evdev_path, sizeof(cfg->evdev_path), "%s", path);
            return;
        }
        (void)close(fd);
    }
}

static void detect_backlight(ps_device_cfg *cfg) {
    static const char root[] = "/sys/class/backlight";
    char best[96] = "";
    DIR *directory = opendir(root);
    struct dirent *entry;
    if (directory == NULL) {
        return;
    }
    while ((entry = readdir(directory)) != NULL) {
        char candidate[96];
        int written;
        if (entry->d_name[0] == '.') {
            continue;
        }
        written = snprintf(candidate, sizeof(candidate), "%s/%s/brightness", root, entry->d_name);
        if (written <= 0 || (size_t)written >= sizeof(candidate) || access(candidate, F_OK) != 0) {
            continue;
        }
        if (best[0] == '\0' || strcmp(candidate, best) < 0) {
            (void)snprintf(best, sizeof(best), "%s", candidate);
        }
    }
    closedir(directory);
    if (best[0] != '\0') {
        (void)snprintf(cfg->backlight_path, sizeof(cfg->backlight_path), "%s", best);
    }
}

ps_err_t ps_device_cfg_detect(ps_device_cfg *cfg) {
    char text[128];
    const char *board_env;
    bool centauri;
    bool k1;
    if (cfg == NULL) {
        return PS_ERR_INVALID;
    }
    ps_device_cfg_defaults(cfg);
    if (read_text("/sys/class/graphics/fb0/virtual_size", text, sizeof(text))) {
        char *end;
        long width = strtol(text, &end, 10);
        if (isdigit((unsigned char)text[0]) && *end == ',' && isdigit((unsigned char)end[1]) &&
            width > 0 && width <= 16384) {
            long height = strtol(end + 1, &end, 10);
            if (*end == '\0' && height > 0 && height <= 16384) {
                cfg->native_width = (int32_t)width;
                cfg->native_height = (int32_t)height;
            }
        }
    }
    board_env = getenv("PICOSCREEN_BOARD_ID");
    if (board_env != NULL && board_env[0] != '\0') {
        copy_clean(cfg->board_id, sizeof(cfg->board_id), board_env);
    } else {
        const char *paths[] = {"/proc/device-tree/model", "/sys/firmware/devicetree/base/model"};
        for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
            if (read_text(paths[i], text, sizeof(text)) && text[0] != '\0') {
                if (contains_ci(text, "centauri") || contains_ci(text, "carbon")) {
                    copy_clean(cfg->board_id, sizeof(cfg->board_id), "centauri-carbon-2");
                } else if (contains_ci(text, "k1") || contains_ci(text, "creality")) {
                    copy_clean(cfg->board_id, sizeof(cfg->board_id), "k1-max");
                }
                break;
            }
        }
    }
    centauri = strcmp(cfg->board_id, "centauri-carbon-2") == 0;
    k1 = strcmp(cfg->board_id, "k1-max") == 0;
    if (centauri) {
        if (cfg->native_width == 0 || cfg->native_height == 0) {
            cfg->native_width = 532;
            cfg->native_height = 300;
        }
        cfg->screen_diagonal_tenths = 35;
    } else if (k1) {
        if (cfg->native_width == 0 || cfg->native_height == 0) {
            cfg->native_width = 480;
            cfg->native_height = 800;
        }
        cfg->display_rotate = 90;
        cfg->screen_diagonal_tenths = 43;
    }
    detect_backlight(cfg);
    detect_evdev(cfg);
    cfg->valid = true;
    return PS_OK;
}
