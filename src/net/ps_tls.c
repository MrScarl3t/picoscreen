/*
 * Purpose: Implements tier-gated mbedTLS transport for non-blocking HTTP sockets.
 * Ownership: Owns per-connection TLS session state; never owns the socket fd.
 * Threading: Single-threaded poll loop; all handshake/I/O is caller-driven.
 * Lifetime: One bounded allocation per connection, freed in close or error paths.
 * Related: net/ps_tls.h, net/ps_http_connect.c, net/ps_http_async.c.
 */
#include "net/ps_tls.h"

#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>

#include "core/ps_time.h"
#include "ps_build_config.h"

#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct ps_tls_session {
    int fd;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt ca;
    mbedtls_ctr_drbg_context ctr_drbg;
    mbedtls_entropy_context entropy;
} ps_tls_session;

static int bio_send(void *context, const unsigned char *data, size_t length) {
    int fd = *(int *)context;
    ssize_t result = send(fd, data, length, MSG_NOSIGNAL);
    if (result >= 0) {
        return (int)result;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    }
    if (errno == EPIPE || errno == ECONNRESET) {
        return MBEDTLS_ERR_NET_CONN_RESET;
    }
    return MBEDTLS_ERR_NET_SEND_FAILED;
}

static int bio_recv(void *context, unsigned char *data, size_t length) {
    int fd = *(int *)context;
    ssize_t result = recv(fd, data, length, 0);
    if (result >= 0) {
        return (int)result;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
        return MBEDTLS_ERR_SSL_WANT_READ;
    }
    if (errno == ECONNRESET) {
        return MBEDTLS_ERR_NET_CONN_RESET;
    }
    return MBEDTLS_ERR_NET_RECV_FAILED;
}

static ps_err_t load_ca(mbedtls_x509_crt *ca) {
    static const char *const bundles[] = {"/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/cert.pem",
                                          "/usr/local/etc/ssl/cert.pem",
                                          "/etc/pki/tls/certs/ca-bundle.crt"};
    const char *override = getenv("PICOSCREEN_TLS_CA");
    if (override != NULL && override[0] != '\0') {
        return mbedtls_x509_crt_parse_file(ca, override) == 0 ? PS_OK : PS_ERR_AUTH;
    }
    for (size_t index = 0; index < sizeof(bundles) / sizeof(bundles[0]); index++) {
        if (mbedtls_x509_crt_parse_file(ca, bundles[index]) == 0) {
            return PS_OK;
        }
    }
    return PS_ERR_AUTH;
}

static ps_err_t map_handshake_error(int error) {
    if (error == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
        return PS_ERR_AUTH;
    }
    if (error == MBEDTLS_ERR_SSL_TIMEOUT || error == MBEDTLS_ERR_NET_CONN_RESET ||
        error == MBEDTLS_ERR_NET_SEND_FAILED || error == MBEDTLS_ERR_NET_RECV_FAILED ||
        error == MBEDTLS_ERR_SSL_ALLOC_FAILED) {
        return PS_ERR_IO;
    }
    return PS_ERR_PROTOCOL;
}

static void session_free(ps_tls_session *session) {
    if (session == NULL) {
        return;
    }
    mbedtls_ssl_free(&session->ssl);
    mbedtls_ssl_config_free(&session->conf);
    mbedtls_x509_crt_free(&session->ca);
    mbedtls_ctr_drbg_free(&session->ctr_drbg);
    mbedtls_entropy_free(&session->entropy);
    free(session);
}

static ps_err_t start_session(ps_tls_conn *conn, int fd, const char *host) {
    static const unsigned char pers[] = "picoscreen-tls";
    ps_tls_session *session = calloc(1, sizeof(*session));
    int result;
    if (session == NULL) {
        return PS_ERR_NOMEM;
    }
    session->fd = fd;
    mbedtls_ssl_init(&session->ssl);
    mbedtls_ssl_config_init(&session->conf);
    mbedtls_x509_crt_init(&session->ca);
    mbedtls_ctr_drbg_init(&session->ctr_drbg);
    mbedtls_entropy_init(&session->entropy);
    result = load_ca(&session->ca);
    if (result != PS_OK) {
        session_free(session);
        return result;
    }
    result = mbedtls_ctr_drbg_seed(&session->ctr_drbg, mbedtls_entropy_func, &session->entropy,
                                   pers, sizeof(pers) - 1);
    if (result != 0) {
        session_free(session);
        return result == MBEDTLS_ERR_CTR_DRBG_ENTROPY_SOURCE_FAILED ? PS_ERR_IO : PS_ERR_PROTOCOL;
    }
    result = mbedtls_ssl_config_defaults(&session->conf, MBEDTLS_SSL_IS_CLIENT,
                                         MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    if (result != 0) {
        session_free(session);
        return PS_ERR_IO;
    }
    mbedtls_ssl_conf_authmode(&session->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&session->conf, &session->ca, NULL);
    mbedtls_ssl_conf_rng(&session->conf, mbedtls_ctr_drbg_random, &session->ctr_drbg);
    mbedtls_ssl_conf_read_timeout(&session->conf, 0);
    result = mbedtls_ssl_setup(&session->ssl, &session->conf);
    if (result != 0) {
        session_free(session);
        return PS_ERR_IO;
    }
    result = mbedtls_ssl_set_hostname(&session->ssl, host);
    if (result != 0) {
        session_free(session);
        return PS_ERR_PROTOCOL;
    }
    mbedtls_ssl_set_bio(&session->ssl, &session->fd, bio_send, bio_recv, NULL);
    conn->fd = fd;
    conn->impl = session;
    conn->active = true;
    conn->want_write = false;
    return PS_OK;
}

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

void ps_tls_conn_init(ps_tls_conn *conn) {
    if (conn == NULL) {
        return;
    }
    memset(conn, 0, sizeof(*conn));
    conn->fd = -1;
}

bool ps_tls_available(void) {
#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
    return true;
#else
    return false;
#endif
}

ps_err_t ps_tls_start(ps_tls_conn *conn, int fd, const char *host) {
#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
    if (conn == NULL || fd < 0 || host == NULL || host[0] == '\0') {
        return PS_ERR_INVALID;
    }
    if (conn->active) {
        return PS_ERR_BUSY;
    }
    conn->fd = fd;
    return start_session(conn, fd, host);
#else
    (void)conn;
    (void)fd;
    (void)host;
    return PS_ERR_UNSUPPORTED;
#endif
}

ps_err_t ps_tls_handshake(ps_tls_conn *conn, bool *want_write) {
    if (want_write != NULL) {
        *want_write = false;
    }
#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
    ps_tls_session *session;
    int result;
    if (conn == NULL || want_write == NULL || !conn->active || conn->impl == NULL) {
        return PS_ERR_INVALID;
    }
    session = (ps_tls_session *)conn->impl;
    result = mbedtls_ssl_handshake(&session->ssl);
    if (result == 0) {
        if (mbedtls_ssl_get_verify_result(&session->ssl) != 0) {
            return PS_ERR_AUTH;
        }
        conn->want_write = false;
        return PS_OK;
    }
    if (result == MBEDTLS_ERR_SSL_WANT_READ) {
        conn->want_write = false;
        return PS_ERR_INCOMPLETE;
    }
    if (result == MBEDTLS_ERR_SSL_WANT_WRITE) {
        conn->want_write = true;
        *want_write = true;
        return PS_ERR_INCOMPLETE;
    }
    return map_handshake_error(result);
#else
    (void)conn;
    (void)want_write;
    return PS_ERR_UNSUPPORTED;
#endif
}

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
    if (conn == NULL || buffer == NULL || !conn->active || conn->impl == NULL) {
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

void ps_tls_close(ps_tls_conn *conn) {
    if (conn == NULL) {
        return;
    }
#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
    if (conn->impl != NULL) {
        session_free((ps_tls_session *)conn->impl);
    }
#endif
    conn->impl = NULL;
    conn->fd = -1;
    conn->active = false;
    conn->want_write = false;
}
