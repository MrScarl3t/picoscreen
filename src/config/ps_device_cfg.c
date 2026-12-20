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

#include "core/ps_atomic_dir.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

void ps_device_cfg_defaults(ps_device_cfg *cfg) {
    if (cfg == NULL) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    (void)snprintf(cfg->fb_path, sizeof(cfg->fb_path), "%s", "/dev/fb0");
    (void)snprintf(cfg->present_mode, sizeof(cfg->present_mode), "%s", "pwrite");
    (void)snprintf(cfg->board_id, sizeof(cfg->board_id), "%s", "unknown");
    cfg->valid = true;
}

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
        ssize_t got = read(fd, buffer + used, sizeof(buffer) - 1 - used);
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
        if (used > PS_DEVICE_CFG_MAX_BYTES) {
            (void)close(fd);
            return PS_ERR_TOO_LARGE;
        }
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
    char temporary[PS_DEVICE_CFG_PATH_MAX + 16];
    size_t length = 0;
    size_t offset = 0;
    int written;
    int fd;
    ps_err_t result;
    if (path == NULL || path[0] == '\0' || cfg == NULL || strlen(path) > PS_DEVICE_CFG_PATH_MAX) {
        return PS_ERR_INVALID;
    }
    written = snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", path);
    if (written < 0 || (size_t)written >= sizeof(temporary)) {
        return PS_ERR_INVALID;
    }
    result = ps_device_cfg_format(cfg, buffer, sizeof(buffer), &length);
    if (result != PS_OK) {
        return result;
    }
    fd = ps_atomic_open_temp(temporary);
    if (fd < 0) {
        return PS_ERR_IO;
    }
    while (offset < length) {
        ssize_t chunk = write(fd, buffer + offset, length - offset);
        if (chunk < 0) {
            if (errno == EINTR) {
                continue;
            }
            (void)close(fd);
            (void)unlink(temporary);
            return PS_ERR_IO;
        }
        if (chunk == 0) {
            (void)close(fd);
            (void)unlink(temporary);
            return PS_ERR_IO;
        }
        offset += (size_t)chunk;
    }
    if (!ps_atomic_sync_file(fd, path, 0644)) {
        (void)close(fd);
        (void)unlink(temporary);
        return PS_ERR_IO;
    }
    if (close(fd) != 0 || rename(temporary, path) != 0) {
        (void)unlink(temporary);
        return PS_ERR_IO;
    }
    return ps_atomic_sync_parent(path) ? PS_OK : PS_ERR_IO;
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
