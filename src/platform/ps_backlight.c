/*
 * Purpose: Writes sysfs backlight levels and runs the idle power state machine.
 * Ownership: Opens at most one brightness fd inside the caller's ps_backlight.
 * Threading: Single-owner; set/step are synchronous and never retry in a loop.
 * Lifetime: fd closes in ps_backlight_close; paths are fixed-size copies.
 * Related: platform/ps_backlight.h, app/ps_app.c.
 */
#include "platform/ps_backlight.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "core/ps_time.h"

#define PS_BACKLIGHT_ROOT "/sys/class/backlight"

static int32_t clamp_percent(int32_t percent) {
    if (percent < 0) {
        return 0;
    }
    if (percent > 100) {
        return 100;
    }
    return percent;
}

static bool ends_with(const char *text, const char *suffix) {
    size_t text_len = strlen(text);
    size_t suffix_len = strlen(suffix);
    return text_len >= suffix_len && strcmp(text + text_len - suffix_len, suffix) == 0;
}

static bool device_usable(const char *directory) {
    char path[PS_BACKLIGHT_PATH_MAX];
    char value[16];
    int fd;
    if (snprintf(path, sizeof(path), "%s/max_brightness", directory) >= (int)sizeof(path)) {
        return false;
    }
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    if (read(fd, value, sizeof(value) - 1) <= 0) {
        close(fd);
        return false;
    }
    close(fd);
    if (snprintf(path, sizeof(path), "%s/brightness", directory) >= (int)sizeof(path)) {
        return false;
    }
    return access(path, W_OK) == 0;
}

const char *ps_backlight_discover(char *path, size_t capacity) {
    char best[PS_BACKLIGHT_PATH_MAX];
    DIR *directory;
    struct dirent *entry;
    bool found = false;
    if (path == NULL || capacity < sizeof(PS_BACKLIGHT_ROOT) + 3) {
        return NULL;
    }
    directory = opendir(PS_BACKLIGHT_ROOT);
    if (directory == NULL) {
        return NULL;
    }
    while ((entry = readdir(directory)) != NULL) {
        char candidate[PS_BACKLIGHT_PATH_MAX];
        if (entry->d_name[0] == '.' ||
            snprintf(candidate, sizeof(candidate), "%s/%s", PS_BACKLIGHT_ROOT, entry->d_name) >=
                (int)sizeof(candidate)) {
            continue;
        }
        if (!device_usable(candidate)) {
            continue;
        }
        if (!found || strcmp(candidate, best) < 0) {
            memcpy(best, candidate, sizeof(best));
            found = true;
        }
    }
    closedir(directory);
    if (!found || strlen(best) >= capacity) {
        return NULL;
    }
    memcpy(path, best, strlen(best) + 1);
    return path;
}

int32_t ps_backlight_value(int32_t percent, int32_t max_value) {
    int64_t scaled;
    if (max_value <= 0) {
        return 0;
    }
    percent = clamp_percent(percent);
    scaled = (int64_t)percent * (int64_t)max_value;
    return (int32_t)((scaled + 50) / 100);
}

static int32_t read_max(const char *max_path) {
    char text[32];
    char *end = NULL;
    long value;
    int fd = open(max_path, O_RDONLY | O_CLOEXEC);
    ssize_t got;
    if (fd < 0) {
        return 0;
    }
    got = read(fd, text, sizeof(text) - 1);
    close(fd);
    if (got <= 0) {
        return 0;
    }
    text[got] = '\0';
    value = strtol(text, &end, 10);
    if (end == text || value <= 0 || value > 1000000L) {
        return 0;
    }
    return (int32_t)value;
}

ps_err_t ps_backlight_open(ps_backlight *bl, const char *path, int32_t percent) {
    char discovered[PS_BACKLIGHT_PATH_MAX];
    char brightness[PS_BACKLIGHT_PATH_MAX];
    char maximum[PS_BACKLIGHT_PATH_MAX];
    char bl_power[PS_BACKLIGHT_PATH_MAX];
    size_t base_len;
    int fd;
    if (bl == NULL) {
        return PS_ERR_INVALID;
    }
    memset(bl, 0, sizeof(*bl));
    bl->fd = -1;
    bl->percent = clamp_percent(percent);
    if (path == NULL || path[0] == '\0') {
        path = ps_backlight_discover(discovered, sizeof(discovered));
        if (path == NULL) {
            return PS_ERR_IO;
        }
    }
    if (ends_with(path, "/brightness")) {
        if (strlen(path) >= sizeof(brightness)) {
            return PS_ERR_TOO_LARGE;
        }
        strcpy(brightness, path);
        base_len = strlen(path) - strlen("/brightness");
    } else {
        base_len = strlen(path);
        if (snprintf(brightness, sizeof(brightness), "%s/brightness", path) >=
            (int)sizeof(brightness)) {
            return PS_ERR_TOO_LARGE;
        }
    }
    if (base_len + strlen("/max_brightness") >= sizeof(maximum)) {
        return PS_ERR_TOO_LARGE;
    }
    memcpy(maximum, brightness, base_len);
    strcpy(maximum + base_len, "/max_brightness");
    bl->max_value = read_max(maximum);
    if (bl->max_value <= 0) {
        return PS_ERR_UNSUPPORTED;
    }
    if (base_len + strlen("/bl_power") < sizeof(bl_power)) {
        int power_fd;
        ssize_t wrote;
        memcpy(bl_power, brightness, base_len);
        strcpy(bl_power + base_len, "/bl_power");
        power_fd = open(bl_power, O_WRONLY | O_CLOEXEC);
        if (power_fd >= 0) {
            wrote = write(power_fd, "0", 1);
            (void)wrote;
            close(power_fd);
        }
    }
    fd = open(brightness, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        return errno == EACCES || errno == EROFS ? PS_ERR_READ_ONLY : PS_ERR_IO;
    }
    strcpy(bl->path, brightness);
    bl->fd = fd;
    ps_backlight_set(bl, bl->percent);
    return PS_OK;
}

bool ps_backlight_apply(ps_backlight *bl, int32_t percent) {
    char text[16];
    int length;
    int32_t value;
    if (bl == NULL || bl->fd <= 2) {
        return false;
    }
    value = ps_backlight_value(percent, bl->max_value);
    length = snprintf(text, sizeof(text), "%d", value);
    if (length <= 0 || lseek(bl->fd, 0, SEEK_SET) < 0) {
        return false;
    }
    if (write(bl->fd, text, (size_t)length) != (ssize_t)length) {
        return false;
    }
    bl->applied = clamp_percent(percent);
    return true;
}

bool ps_backlight_set(ps_backlight *bl, int32_t percent) {
    if (bl == NULL) {
        return false;
    }
    bl->percent = clamp_percent(percent);
    return ps_backlight_apply(bl, bl->percent);
}

void ps_backlight_close(ps_backlight *bl) {
    if (bl == NULL) {
        return;
    }
    if (bl->fd > 2) {
        ps_backlight_apply(bl, bl->percent);
        close(bl->fd);
    }
    memset(bl, 0, sizeof(*bl));
    bl->fd = -1;
}

void ps_power_set_auto_sleep(ps_power *power, int32_t auto_sleep_s) {
    int64_t off_ms;
    if (power == NULL) {
        return;
    }
    off_ms = auto_sleep_s > 0 ? (int64_t)auto_sleep_s * 1000 : 0;
    if (off_ms <= 0) {
        power->off_after_ms = 0;
        power->dim_after_ms = 0;
        return;
    }
    power->off_after_ms = off_ms;
    power->dim_after_ms = off_ms * 2 / 3;
    if (power->dim_after_ms < 1000) {
        power->dim_after_ms = off_ms;
    }
}

void ps_power_init(ps_power *power, int32_t auto_sleep_s, int32_t dim_percent) {
    if (power == NULL) {
        return;
    }
    memset(power, 0, sizeof(*power));
    power->dim_percent = clamp_percent(dim_percent);
    power->state = PS_POWER_AWAKE;
    power->last_activity_ms = ps_now_ms();
    ps_power_set_auto_sleep(power, auto_sleep_s);
}

void ps_power_wake(ps_power *power, ps_backlight *bl, int64_t now) {
    if (power == NULL) {
        return;
    }
    power->last_activity_ms = now;
    power->state = PS_POWER_AWAKE;
    ps_backlight_apply(bl, bl->percent);
}

bool ps_power_touch(ps_power *power, ps_backlight *bl, bool pressed, int64_t now) {
    if (power == NULL) {
        return false;
    }
    if (!pressed) {
        power->last_activity_ms = now;
        if (power->swallow) {
            power->swallow = false;
            return false;
        }
        return true;
    }
    if (power->swallow) {
        power->last_activity_ms = now;
        return false;
    }
    if (power->state != PS_POWER_AWAKE) {
        ps_power_wake(power, bl, now);
        power->swallow = true;
        return false;
    }
    power->last_activity_ms = now;
    return true;
}

void ps_power_step(ps_power *power, ps_backlight *bl, int64_t now) {
    int64_t idle;
    if (power == NULL || power->off_after_ms <= 0 || power->state == PS_POWER_OFF) {
        return;
    }
    idle = now - power->last_activity_ms;
    if (idle >= power->off_after_ms) {
        power->state = PS_POWER_OFF;
        ps_backlight_apply(bl, 0);
    } else if (idle >= power->dim_after_ms && power->state == PS_POWER_AWAKE) {
        power->state = PS_POWER_DIM;
        ps_backlight_apply(bl, power->dim_percent);
    }
}
