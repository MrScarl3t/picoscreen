/*
 * Purpose: Constructs async HTTP requests and opens or aborts their transport.
 * Ownership: Owns the job socket once opened; caller owns the job structure.
 * Threading: Single poll-loop owner; no background workers.
 * Lifetime: Request buffers are stack or job-owned; abort closes the socket.
 * Related: net/ps_http_async.c, net/ps_http_async.h.
 */
#include "core/ps_time.h"
#include "net/ps_http_async.h"
#include "net/ps_http_internal.h"
#include "net/ps_tls.h"
#include "ps_build_config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void ps_http_async_reset(ps_http_async *job) {
    if (job == NULL)
        return;
    job->fd = -1;
    job->state = PS_HTTP_ASYNC_IDLE;
    ps_tls_conn_init(&job->tls);
    job->error = PS_OK;
    job->deadline_ms = 0;
    job->request_length = 0;
    job->request_sent = 0;
    job->post_length = 0;
    job->post_sent = 0;
    memset(job->request, 0, sizeof(job->request));
    job->raw = NULL;
    job->raw_length = 0;
    job->header_length = 0;
    job->header_ready = false;
    job->chunked = false;
    job->chunks = (ps_http_chunk_cursor){0};
}
static ps_err_t start_job(ps_http_async *job, const ps_url *url, const ps_url *address,
                          const ps_http_timeouts *timeouts, const char *request,
                          size_t request_length) {
    ps_http_timeouts defaults;
    int fd = -1;
    ps_err_t result;
    if (timeouts == NULL) {
        ps_http_timeouts_default(&defaults);
        timeouts = &defaults;
    }
    if (request_length == 0 || request_length >= sizeof(job->request))
        return PS_ERR_TOO_LARGE;
    if (url->tls && !ps_tls_available())
        return PS_ERR_UNSUPPORTED;
    if (ps_http_async_active(job))
        return PS_ERR_BUSY;
    int64_t now = ps_now_ms();
    if (now < 0)
        return PS_ERR_IO;
    ps_http_async_reset(job);
    memcpy(job->request, request, request_length);
    job->request_length = request_length;
    result = ps_http_open_socket(address ? address : url, &fd);
    if (result != PS_OK) {
        ps_http_async_reset(job);
        return result;
    }
    if (url->tls) {
        result = ps_tls_start(&job->tls, fd, url->host);
        if (result != PS_OK) {
            close(fd);
            ps_http_async_reset(job);
            return result;
        }
    }
    job->fd = fd;
    job->state = PS_HTTP_ASYNC_CONNECTING;
    job->deadline_ms = now + (int64_t)timeouts->total_ms;
    return PS_OK;
}
ps_err_t ps_http_async_begin(ps_http_async *job, const ps_url *url, const char *path,
                             const char *token, const ps_http_timeouts *timeouts) {
    return ps_http_async_begin_address(job, url, NULL, path, token, timeouts);
}
ps_err_t ps_http_async_begin_address(ps_http_async *job, const ps_url *url, const ps_url *address,
                                     const char *path, const char *token,
                                     const ps_http_timeouts *timeouts) {
    char request[PS_HTTP_MAX_REQUEST];
    size_t length = 0;
    ps_err_t result;
    if (job == NULL || url == NULL || path == NULL || path[0] != '/' ||
        !ps_http_safe_text(path, PS_HTTP_MAX_PATH) || !ps_http_safe_text(token, PS_HTTP_MAX_TOKEN))
        return PS_ERR_INVALID;
    result = ps_http_build_request(url, path, token, request, sizeof(request), &length);
    if (result != PS_OK)
        return result;
    return start_job(job, url, address, timeouts, request, length);
}
static ps_err_t build_post(const ps_url *url, const char *path, const char *content_type,
                           const char *body, size_t body_length, const char *token, char *request,
                           size_t capacity, size_t *length) {
    char host[PS_URL_HOST_MAX + 16];
    const char *auth = token != NULL && token[0] != '\0' ? token : NULL;
    int written;
    if (content_type == NULL || body == NULL || memchr(body, '\0', body_length) != NULL ||
        !ps_http_safe_text(content_type, 64))
        return PS_ERR_INVALID;
    if (!ps_url_format_host(url, host, sizeof(host))) {
        return PS_ERR_TOO_LARGE;
    }
    if (auth != NULL) {
        written = snprintf(request, capacity,
                           "POST %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: picoscreen/%s\r\n"
                           "Accept: application/json\r\nContent-Type: %s\r\n"
                           "Content-Length: %zu\r\nAuthorization: Bearer %s\r\n"
                           "Connection: close\r\n\r\n",
                           path, host, PS_VERSION, content_type, body_length, auth);
    } else {
        written = snprintf(request, capacity,
                           "POST %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: picoscreen/%s\r\n"
                           "Accept: application/json\r\nContent-Type: %s\r\n"
                           "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                           path, host, PS_VERSION, content_type, body_length);
    }
    if (written < 0 || (size_t)written >= capacity)
        return PS_ERR_TOO_LARGE;
    *length = (size_t)written;
    return PS_OK;
}
ps_err_t ps_http_async_begin_post(ps_http_async *job, const ps_url *url, const char *path,
                                  const char *content_type, const char *body, size_t body_length,
                                  const char *token, const ps_http_timeouts *timeouts) {
    char request[PS_HTTP_MAX_REQUEST];
    size_t length = 0;
    ps_err_t result;
    if (job == NULL || url == NULL || path == NULL || path[0] != '/' ||
        !ps_http_safe_text(path, PS_HTTP_MAX_PATH) || !ps_http_safe_text(token, PS_HTTP_MAX_TOKEN))
        return PS_ERR_INVALID;
    if (body_length > PS_HTTP_MAX_BODY)
        return PS_ERR_TOO_LARGE;
    result = build_post(url, path, content_type, body, body_length, token, request, sizeof(request),
                        &length);
    if (result != PS_OK)
        return result;
    result = start_job(job, url, NULL, timeouts, request, length);
    if (result == PS_OK) {
        job->raw = malloc(PS_HTTP_MAX_RAW);
        if (job->raw == NULL) {
            ps_http_async_abort(job);
            return PS_ERR_NOMEM;
        }
        memcpy(job->raw, body, body_length);
        job->post_length = body_length;
    }
    return result;
}

void ps_http_async_abort(ps_http_async *job) {
    if (job == NULL)
        return;
    if (job->tls.active)
        ps_tls_close(&job->tls);
    if (job->fd > 0)
        close(job->fd);
    free(job->raw);
    job->raw = NULL;
    ps_http_async_reset(job);
}
