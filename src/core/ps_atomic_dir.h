/*
 * Purpose: Creates and syncs files for atomic replacement.
 * Ownership: Caller owns returned file descriptors and temporary paths.
 * Threading: Caller serializes access to the destination.
 * Lifetime: No retained resources or allocation.
 * Related: config writers and layout/ps_layout_write.c.
 */
#ifndef PS_ATOMIC_DIR_H
#define PS_ATOMIC_DIR_H

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static inline int ps_atomic_open_temp(char *path) {
#if defined(__linux__) && defined(_GNU_SOURCE)
    return mkostemp(path, O_CLOEXEC);
#else
    int fd = mkstemp(path);
    if (fd >= 0 && fcntl(fd, F_SETFD, FD_CLOEXEC) != 0) {
        close(fd);
        unlink(path);
        return -1;
    }
    return fd;
#endif
}

static inline bool ps_atomic_sync_file(int fd, const char *path, mode_t mode) {
    struct stat existing;
    if (lstat(path, &existing) == 0) {
        if (S_ISREG(existing.st_mode))
            mode &= existing.st_mode;
    } else if (errno != ENOENT) {
        return false;
    }
    return fchmod(fd, mode) == 0 && fsync(fd) == 0;
}

static inline bool ps_atomic_sync_parent(const char *path) {
    char directory[512];
    const char *slash = strrchr(path, '/');
    const char *name = ".";
    if (slash != NULL) {
        size_t length = slash == path ? 1u : (size_t)(slash - path);
        if (length >= sizeof(directory))
            return false;
        memcpy(directory, path, length);
        directory[length] = '\0';
        name = directory;
    }
    int fd = open(name, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return false;
    bool ok = fsync(fd) == 0;
    return close(fd) == 0 && ok;
}

#endif
