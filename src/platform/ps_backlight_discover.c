/*
 * Purpose: Discovers a usable sysfs backlight device deterministically.
 * Ownership: Uses temporary directory/file handles; caller owns output path.
 * Threading: Single caller thread; no shared mutable state.
 * Lifetime: Closes temporary descriptors before returning copied paths.
 * Related: platform/ps_backlight.c, platform/ps_backlight.h.
 */
#include "platform/ps_backlight.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PS_BACKLIGHT_ROOT "/sys/class/backlight"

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
    ssize_t got = read(fd, value, sizeof(value) - 1);
    if (got <= 0) {
        close(fd);
        return false;
    }
    close(fd);
    value[got] = '\0';
    if (strtol(value, NULL, 10) <= 0)
        return false;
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
