#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "config/ps_printers_int.h"

#include "core/ps_atomic_dir.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

bool ps_printers_derive_path(const char *config_path, char *out, size_t cap) {
    const char *slash;
    size_t prefix;
    int written;
    if (config_path == NULL || config_path[0] == '\0') {
        return false;
    }
    slash = strrchr(config_path, '/');
    if (slash == NULL) {
        written = snprintf(out, cap, "printers.cfg");
        return written >= 0 && (size_t)written < cap;
    }
    prefix = (size_t)(slash - config_path) + 1u;
    if (prefix + 12u >= cap) {
        return false;
    }
    written = snprintf(out, cap, "%.*sprinters.cfg", (int)prefix, config_path);
    return written >= 0 && (size_t)written < cap && (size_t)written < PS_PRINTERS_PATH_MAX;
}

bool ps_printers_load(void) {
    ps_printers_store *store = ps_printers_state();
    char buffer[PS_PRINTERS_FILE_MAX + 1];
    size_t used = 0;
    int fd = open(store->path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    for (;;) {
        ssize_t got;
        if (used >= sizeof(buffer)) {
            (void)close(fd);
            return false;
        }
        got = read(fd, buffer + used, sizeof(buffer) - used);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            (void)close(fd);
            return false;
        }
        if (got == 0) {
            break;
        }
        used += (size_t)got;
        if (used > PS_PRINTERS_FILE_MAX) {
            (void)close(fd);
            return false;
        }
    }
    (void)close(fd);
    if (used == 0 || memchr(buffer, '\0', used) != NULL) {
        return false;
    }
    buffer[used] = '\0';
    return ps_printers_parse_text(buffer);
}

static ps_err_t append(char *buffer, size_t capacity, size_t *used, const char *format, ...) {
    va_list args;
    int written;
    size_t remaining;
    if (*used >= capacity) {
        return PS_ERR_TOO_LARGE;
    }
    remaining = capacity - *used;
    va_start(args, format);
    written = vsnprintf(buffer + *used, remaining, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= remaining) {
        return PS_ERR_TOO_LARGE;
    }
    *used += (size_t)written;
    return PS_OK;
}

ps_err_t ps_printers_save(void) {
    ps_printers_store *store = ps_printers_state();
    char buffer[PS_PRINTERS_FILE_MAX];
    char temporary[PS_PRINTERS_TMP_MAX];
    size_t used = 0;
    size_t offset = 0;
    size_t index;
    int written;
    int fd;
    ps_err_t result;
    if (store->path[0] == '\0' || strlen(store->path) >= PS_PRINTERS_PATH_MAX - 8u) {
        return PS_ERR_IO;
    }
    written = snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", store->path);
    if (written < 0 || (size_t)written >= sizeof(temporary)) {
        return PS_ERR_INVALID;
    }
    result = append(buffer, sizeof(buffer), &used,
                    "# PicoScreen printer profiles\nversion: %d\nactive: %lu\n",
                    PS_PRINTERS_VERSION, (unsigned long)store->active);
    for (index = 0; result == PS_OK && index < store->count; index++) {
        const ps_printer_profile *profile = &store->profiles[index];
        result = append(buffer, sizeof(buffer), &used, "printer: %s|%s|%ld%s\n", profile->name,
                        profile->host, (long)profile->port, profile->tls ? "|https" : "");
        if (result == PS_OK) {
            result =
                append(buffer, sizeof(buffer), &used, "caps: %s|%s|%u\n", profile->caps.firmware,
                       profile->caps.kinematics, ps_printers_caps_flags(&profile->caps));
        }
    }
    if (result != PS_OK) {
        return result;
    }
    fd = ps_atomic_open_temp(temporary);
    if (fd < 0) {
        return PS_ERR_IO;
    }
    while (offset < used) {
        ssize_t chunk = write(fd, buffer + offset, used - offset);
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
    if (!ps_atomic_sync_file(fd, store->path, 0644)) {
        (void)close(fd);
        (void)unlink(temporary);
        return PS_ERR_IO;
    }
    if (close(fd) != 0) {
        (void)unlink(temporary);
        return PS_ERR_IO;
    }
    if (rename(temporary, store->path) != 0) {
        (void)unlink(temporary);
        return PS_ERR_IO;
    }
    return ps_atomic_sync_parent(store->path) ? PS_OK : PS_ERR_IO;
}
