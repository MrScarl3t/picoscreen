/*
 * Purpose: Supplies WebSocket masking and handshake entropy.
 * Ownership: Writes only the caller's buffer and closes temporary descriptors.
 * Threading: No shared state; may be called by the session owner thread.
 * Lifetime: No allocation; entropy remains in the caller's buffer.
 * Related: net/ps_ws_internal.h, net/ps_ws_send.c, net/ps_ws_handshake.c.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "net/ps_ws_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/random.h>
#include <unistd.h>

static ps_err_t urandom_bytes(uint8_t *out, size_t length) {
    int fd;
    size_t offset = 0;
    do {
        fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) {
        return PS_ERR_IO;
    }
    while (offset < length) {
        ssize_t received = read(fd, out + offset, length - offset);
        if (received > 0) {
            offset += (size_t)received;
            continue;
        }
        if (received < 0 && errno == EINTR) {
            continue;
        }
        close(fd);
        return PS_ERR_IO;
    }
    close(fd);
    return PS_OK;
}

ps_err_t ps_ws_random_bytes(uint8_t *out, size_t length) {
    size_t offset = 0;
    if (out == NULL && length > 0) {
        return PS_ERR_INVALID;
    }
    if (length == 0) {
        return PS_OK;
    }
    while (offset < length) {
        ssize_t received = getrandom(out + offset, length - offset, 0);
        if (received > 0) {
            offset += (size_t)received;
            continue;
        }
        if (received < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    if (offset == length) {
        return PS_OK;
    }
    return urandom_bytes(out + offset, length - offset);
}
