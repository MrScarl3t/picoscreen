/*
 * Purpose: Implements TLS read/write and deadline-bound connection helper.
 * Ownership: Uses the caller's connection; never owns the socket fd.
 * Threading: Single-threaded transport; caller drives asynchronous I/O.
 * Lifetime: Uses existing connection state; no per-call allocation.
 * Related: net/ps_tls.c, net/ps_tls_internal.h, net/ps_http_connect.c.
 */
#include "net/ps_tls_internal.h"

#include <errno.h>
#include <limits.h>
#include <poll.h>

#include "core/ps_time.h"

#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
static ps_err_t wait_ready(int fd, short events, int64_t deadline) {
    for (;;) {
        struct pollfd item;
        int64_t now = ps_now_ms();
        int timeout;
        int result;
        if (now < 0) {
            return PS_ERR_IO;
        }
        if (now >= deadline) {
            return PS_ERR_TIMEOUT;
        }
        timeout = deadline - now > (int64_t)INT_MAX ? INT_MAX : (int)(deadline - now);
        item.fd = fd;
        item.events = events;
        item.revents = 0;
        result = poll(&item, 1, timeout);
        if (result > 0) {
            if ((item.revents & POLLNVAL) != 0) {
                return PS_ERR_IO;
            }
            return PS_OK;
        }
        if (result == 0) {
            return PS_ERR_TIMEOUT;
        }
        if (errno != EINTR) {
            return PS_ERR_IO;
        }
    }
}
#endif /* PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS */

ps_err_t ps_tls_connect(ps_tls_conn *conn, int fd, const char *host, int64_t deadline) {
#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
    ps_err_t status = ps_tls_start(conn, fd, host);
    if (status != PS_OK) {
        return status;
    }
    for (;;) {
        bool want_write = false;
        ps_err_t next = ps_tls_handshake(conn, &want_write);
        if (next == PS_OK) {
            return PS_OK;
        }
        if (next != PS_ERR_INCOMPLETE) {
            ps_tls_close(conn);
            return next;
        }
        next = wait_ready(fd, want_write ? POLLOUT : POLLIN, deadline);
        if (next != PS_OK) {
            ps_tls_close(conn);
            return next;
        }
    }
#else
    (void)conn;
    (void)fd;
    (void)host;
    (void)deadline;
    return PS_ERR_UNSUPPORTED;
#endif
}

ssize_t ps_tls_read(ps_tls_conn *conn, void *buffer, size_t capacity) {
#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
    ps_tls_session *session;
    int result;
    if (conn == NULL || buffer == NULL || capacity == 0 || !conn->active || conn->impl == NULL) {
        errno = EINVAL;
        return -1;
    }
    session = (ps_tls_session *)conn->impl;
    result = mbedtls_ssl_read(&session->ssl, (unsigned char *)buffer, capacity);
    if (result > 0) {
        return (ssize_t)result;
    }
    if (result == 0 || result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
        return 0;
    }
    if (result == MBEDTLS_ERR_SSL_WANT_READ) {
        conn->want_write = false;
        errno = EAGAIN;
        return -1;
    }
    if (result == MBEDTLS_ERR_SSL_WANT_WRITE) {
        conn->want_write = true;
        errno = EAGAIN;
        return -1;
    }
    if (result == MBEDTLS_ERR_SSL_TIMEOUT) {
        errno = ETIMEDOUT;
    } else {
        errno = EIO;
    }
    return -1;
#else
    (void)conn;
    (void)buffer;
    (void)capacity;
    errno = ENOTSUP;
    return -1;
#endif
}

ssize_t ps_tls_write(ps_tls_conn *conn, const void *buffer, size_t capacity) {
#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
    ps_tls_session *session;
    int result;
    if (conn == NULL || buffer == NULL || capacity == 0 || !conn->active || conn->impl == NULL) {
        errno = EINVAL;
        return -1;
    }
    session = (ps_tls_session *)conn->impl;
    result = mbedtls_ssl_write(&session->ssl, (const unsigned char *)buffer, capacity);
    if (result >= 0) {
        return (ssize_t)result;
    }
    if (result == MBEDTLS_ERR_SSL_WANT_READ) {
        conn->want_write = false;
        errno = EAGAIN;
        return -1;
    }
    if (result == MBEDTLS_ERR_SSL_WANT_WRITE) {
        conn->want_write = true;
        errno = EAGAIN;
        return -1;
    }
    errno = result == MBEDTLS_ERR_SSL_TIMEOUT ? ETIMEDOUT : EIO;
    return -1;
#else
    (void)conn;
    (void)buffer;
    (void)capacity;
    errno = ENOTSUP;
    return -1;
#endif
}
