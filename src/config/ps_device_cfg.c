/*
 * Purpose: Owns hardware profile defaults, file load/save, and first-run seeding.
 * Ownership: Writes only into caller-owned cfg/buffers; opens files transiently.
 * Threading: No shared state; callers serialize access to a cfg instance.
 * Lifetime: Fixed stack buffers, no heap; save leaves a single atomic target file.
 * Related: config/ps_device_cfg.h, ps_device_cfg_parse.c, ps_device_cfg_format.c.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "config/ps_device_cfg.h"

#include "core/ps_file_atomic.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

ps_err_t ps_device_cfg_load(ps_device_cfg *cfg, const char *path) {
    char buffer[PS_DEVICE_CFG_MAX_BYTES + 1];
    ps_device_cfg temp;
    size_t used = 0;
    int fd;
    if (cfg == NULL || path == NULL || path[0] == '\0') {
        return PS_ERR_INVALID;
    }
    ps_device_cfg_defaults(cfg);
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return PS_ERR_IO;
    }
    for (;;) {
        ssize_t got;
        if (used == PS_DEVICE_CFG_MAX_BYTES) {
            char extra;
            do {
                got = read(fd, &extra, 1);
            } while (got < 0 && errno == EINTR);
            if (got < 0) {
                (void)close(fd);
                return PS_ERR_IO;
            }
            if (got > 0) {
                (void)close(fd);
                return PS_ERR_TOO_LARGE;
            }
            break;
        }
        got = read(fd, buffer + used, PS_DEVICE_CFG_MAX_BYTES - used);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            (void)close(fd);
            return PS_ERR_IO;
        }
        if (got == 0) {
            break;
        }
        used += (size_t)got;
    }
    (void)close(fd);
    if (used == 0 || memchr(buffer, '\0', used) != NULL) {
        return PS_ERR_INVALID;
    }
    buffer[used] = '\0';
    if (ps_device_cfg_parse(&temp, buffer) != PS_OK) {
        return PS_ERR_INVALID;
    }
    *cfg = temp;
    return PS_OK;
}

ps_err_t ps_device_cfg_save(const char *path, const ps_device_cfg *cfg) {
    char buffer[PS_DEVICE_CFG_MAX_BYTES];
    size_t length = 0;
    ps_err_t result;
    if (path == NULL || path[0] == '\0' || cfg == NULL || strlen(path) > PS_DEVICE_CFG_PATH_MAX) {
        return PS_ERR_INVALID;
    }
    result = ps_device_cfg_format(cfg, buffer, sizeof(buffer), &length);
    if (result != PS_OK) {
        return result;
    }
    return ps_file_atomic_write(path, buffer, length);
}

ps_err_t ps_device_cfg_seed(ps_device_cfg *cfg, const char *profile_path, const char *device_path) {
    ps_device_cfg temp;
    if (cfg == NULL) {
        return PS_ERR_INVALID;
    }
    if (device_path != NULL && device_path[0] != '\0' &&
        ps_device_cfg_load(cfg, device_path) == PS_OK) {
        return PS_OK;
    }
    ps_device_cfg_defaults(cfg);
    if (profile_path != NULL && profile_path[0] != '\0' &&
        ps_device_cfg_load(&temp, profile_path) == PS_OK) {
        *cfg = temp;
    } else if (ps_device_cfg_detect(&temp) == PS_OK) {
        *cfg = temp;
    }
    if (device_path != NULL && device_path[0] != '\0') {
        return ps_device_cfg_save(device_path, cfg);
    }
    return PS_OK;
}
