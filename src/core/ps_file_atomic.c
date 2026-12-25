#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "core/ps_file_atomic.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool sync_file(int fd, const char *path) {
    struct stat existing;
    mode_t mode = 0644;
    if (lstat(path, &existing) == 0) {
        if (S_ISREG(existing.st_mode)) {
            mode = (mode_t)(existing.st_mode & 0777);
            if (geteuid() == 0) {
                struct stat staged;
                if (fstat(fd, &staged) != 0 ||
                    ((staged.st_uid != existing.st_uid || staged.st_gid != existing.st_gid) &&
                     fchown(fd, existing.st_uid, existing.st_gid) != 0))
                    return false;
            }
        }
    } else if (errno != ENOENT) {
        return false;
    }
    return fchmod(fd, mode) == 0 && fsync(fd) == 0;
}

ps_err_t ps_file_atomic_stream(const char *path, bool (*emit)(FILE *, void *), void *context) {
    char temporary[512];
    char directory[512];
    if (!path || !*path || !emit)
        return PS_ERR_INVALID;
    int length = snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", path);
    if (length < 0 || (size_t)length >= sizeof(temporary))
        return PS_ERR_INVALID;
    const char *slash = strrchr(path, '/');
    const char *parent = ".";
    if (slash) {
        size_t prefix = slash == path ? 1u : (size_t)(slash - path);
        memcpy(directory, path, prefix);
        directory[prefix] = '\0';
        parent = directory;
    }
    int dirfd = open(parent, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dirfd < 0)
        return PS_ERR_IO;
    /* mkostemp creates with O_CREAT | O_EXCL, which rejects symlinks. */
    int fd = mkostemp(temporary, O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) {
        close(dirfd);
        return PS_ERR_IO;
    }
    FILE *stream = fdopen(fd, "wb");
    bool ok = false;
    if (stream) {
        ok = emit(stream, context) && !ferror(stream);
        if (fflush(stream) != 0)
            ok = false;
        if (ok)
            ok = sync_file(fd, path);
        if (fclose(stream) != 0)
            ok = false;
    } else {
        close(fd);
    }
    if (ok && rename(temporary, path) != 0)
        ok = false;
    if (!ok) {
        unlink(temporary);
        (void)close(dirfd);
        return PS_ERR_IO;
    }
    /* The rename committed the replacement; report post-rename fsync/close issues explicitly. */
    if (fsync(dirfd) != 0) {
        fprintf(stderr, "picoscreen: atomic write committed but directory fsync failed: %s\n",
                path);
        (void)close(dirfd);
        return PS_ERR_IO;
    }
    if (close(dirfd) != 0) {
        fprintf(stderr, "picoscreen: atomic write committed but directory close failed: %s\n",
                path);
    }
    return PS_OK;
}

typedef struct {
    const void *data;
    size_t length;
} atomic_bytes;

static bool emit_bytes(FILE *stream, void *context) {
    const atomic_bytes *bytes = context;
    return !bytes->length || fwrite(bytes->data, 1, bytes->length, stream) == bytes->length;
}

ps_err_t ps_file_atomic_write(const char *path, const void *data, size_t length) {
    if (!data && length)
        return PS_ERR_INVALID;
    atomic_bytes bytes = {data, length};
    return ps_file_atomic_stream(path, emit_bytes, &bytes);
}
