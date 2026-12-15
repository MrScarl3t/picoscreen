/*
 * Purpose: Declares the compile-gated non-blocking TLS transport used by HTTP.
 * Ownership: Caller owns ps_tls_conn and the socket fd; conn owns only TLS session state.
 * Threading: Single-threaded poll loop; no background work or shared globals.
 * Lifetime: start/connect allocate one session; close frees it and never closes the fd.
 * Related: net/ps_http_connect.c, net/ps_http_async.c, net/ps_tls.c.
 */
#ifndef PS_TLS_H
#define PS_TLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#include "core/ps_err.h"

typedef struct ps_tls_conn {
    int fd;
    void *impl;
    bool active;
    /* Last non-blocking wait direction: true = POLLOUT, false = POLLIN. */
    bool want_write;
} ps_tls_conn;

/* Resets to inactive without freeing (call close first when active). */
void ps_tls_conn_init(ps_tls_conn *conn);
/* True only when this tier allows TLS and mbedTLS was compiled in. */
bool ps_tls_available(void);
/* Creates TLS state for fd/host; PS_ERR_UNSUPPORTED when TLS is not built in. */
ps_err_t ps_tls_start(ps_tls_conn *conn, int fd, const char *host);
/* Non-blocking handshake step: PS_OK done, PS_ERR_INCOMPLETE needs poll(want). */
ps_err_t ps_tls_handshake(ps_tls_conn *conn, bool *want_write);
/* Starts TLS and completes the handshake synchronously within deadline. */
ps_err_t ps_tls_connect(ps_tls_conn *conn, int fd, const char *host, int64_t deadline);
/* Non-blocking TLS I/O: >0 bytes, 0 EOF, -1 with errno=EAGAIN when retry. */
ssize_t ps_tls_read(ps_tls_conn *conn, void *buffer, size_t capacity);
ssize_t ps_tls_write(ps_tls_conn *conn, const void *buffer, size_t capacity);
/* Frees TLS state and returns to inactive; the caller still closes the fd. */
void ps_tls_close(ps_tls_conn *conn);

#endif /* PS_TLS_H */
