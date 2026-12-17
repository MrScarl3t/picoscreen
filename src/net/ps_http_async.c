/*
 * Purpose: Runs one HTTP GET/POST without blocking the single poll() loop.
 * Ownership: Owns its socket only; the response belongs to the caller.
 * Threading: Single-threaded; one job per descriptor at a time.
 * Lifetime: Buffers are struct members; abort/complete closes the socket.
 * Related: net/ps_http_async.h, net/ps_http_internal.h.
 */
#include "net/ps_http_async.h"
#include "core/ps_time.h"
#include "net/ps_http_internal.h"
#include "net/ps_tls.h"
#include "ps_build_config.h"
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
static size_t header_end(const char *raw, size_t length) {
    size_t index;
    for (index = 0; index + 3 < length; index++) {
        if (raw[index] == '\r' && raw[index + 1] == '\n' && raw[index + 2] == '\r' &&
            raw[index + 3] == '\n')
            return index + 4;
    }
    return 0;
}
static bool chunked_body_done(const ps_http_async *job) {
    const char *tail;
    if (job->raw_length < job->header_length + 5)
        return false;
    tail = job->raw + job->raw_length - 5;
    return memcmp(tail, "0\r\n\r\n", 5) == 0;
}
static ps_err_t finish_body(ps_http_async *job, ps_http_response *response, bool eof) {
    const char *body = job->raw + job->header_length;
    size_t available = job->raw_length - job->header_length;
    size_t length;
    if (job->chunked) {
        if (!eof && !chunked_body_done(job))
            return PS_ERR_INCOMPLETE;
        {
            ps_err_t decoded = ps_http_decode_chunked(body, available, response);
            if (decoded != PS_OK)
                return decoded;
        }
    } else {
        length = response->has_content_length ? response->content_length : available;
        if (length > PS_HTTP_MAX_BODY)
            return PS_ERR_TOO_LARGE;
        if (available < length)
            return PS_ERR_INCOMPLETE;
        memcpy(response->body, body, length);
        response->body[length] = '\0';
        response->body_length = length;
    }
    if (response->status == 401 || response->status == 403)
        return PS_ERR_AUTH;
    if (response->status < 200 || response->status >= 300)
        return PS_ERR_HTTP;
    return PS_OK;
}
static bool finish(ps_http_async *job, ps_err_t error) {
    if (job->tls.active)
        ps_tls_close(&job->tls);
    if (job->fd >= 0)
        close(job->fd);
    job->fd = -1;
    job->state = PS_HTTP_ASYNC_IDLE;
    job->error = error;
    return true;
}
static bool receive_ready(ps_http_async *job, ps_http_response *response) {
    if (job->header_ready)
        memcpy(response, job->response_header, sizeof(job->response_header));
    for (;;) {
        ssize_t received;
        ps_err_t parsed;
        if (job->raw_length >= sizeof(job->raw))
            return finish(job, PS_ERR_TOO_LARGE);
        received = job->tls.active ? ps_tls_read(&job->tls, job->raw + job->raw_length,
                                                 sizeof(job->raw) - job->raw_length)
                                   : recv(job->fd, job->raw + job->raw_length,
                                          sizeof(job->raw) - job->raw_length, 0);
        if (received == 0)
            return finish(job,
                          job->header_ready ? finish_body(job, response, true) : PS_ERR_PROTOCOL);
        if (received < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                return false;
            return finish(job, PS_ERR_IO);
        }
        job->raw_length += (size_t)received;
        if (!job->header_ready) {
            job->header_length = header_end(job->raw, job->raw_length);
            if (job->header_length == 0)
                continue;
            ps_http_response_reset(response);
            parsed = ps_http_parse_headers(job->raw, job->header_length, response, &job->chunked);
            if (parsed != PS_OK)
                return finish(job, parsed);
            memcpy(job->response_header, response, sizeof(job->response_header));
            job->header_ready = true;
            if (response->status == 401 || response->status == 403)
                return finish(job, PS_ERR_AUTH);
        }
        parsed = finish_body(job, response, false);
        if (parsed != PS_ERR_INCOMPLETE)
            return finish(job, parsed);
    }
}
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
    job->raw_length = 0;
    job->header_length = 0;
    job->header_ready = false;
    job->chunked = false;
}
static ps_err_t start_job(ps_http_async *job, const ps_url *url, const ps_http_timeouts *timeouts,
                          const char *request, size_t request_length) {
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
    ps_http_async_reset(job);
    memcpy(job->request, request, request_length);
    job->request_length = request_length;
    result = ps_http_open_socket(url, &fd);
    if (result != PS_OK)
        return result;
    if (url->tls) {
        result = ps_tls_start(&job->tls, fd, url->host);
        if (result != PS_OK) {
            close(fd);
            ps_tls_conn_init(&job->tls);
            return result;
        }
    }
    job->fd = fd;
    job->state = PS_HTTP_ASYNC_CONNECTING;
    job->deadline_ms = ps_now_ms() + (int64_t)timeouts->total_ms;
    return PS_OK;
}
ps_err_t ps_http_async_begin(ps_http_async *job, const ps_url *url, const char *path,
                             const char *token, const ps_http_timeouts *timeouts) {
    char request[PS_HTTP_MAX_REQUEST];
    size_t length = 0;
    ps_err_t result;
    if (job == NULL || url == NULL || path == NULL || path[0] != '/' ||
        !ps_http_safe_text(path, PS_HTTP_MAX_PATH) || !ps_http_safe_text(token, PS_HTTP_MAX_TOKEN))
        return PS_ERR_INVALID;
    result = ps_http_build_request(url, path, token, request, sizeof(request), &length);
    if (result != PS_OK)
        return result;
    return start_job(job, url, timeouts, request, length);
}
static ps_err_t build_post(const ps_url *url, const char *path, const char *content_type,
                           const char *body, size_t body_length, const char *token, char *request,
                           size_t capacity, size_t *length) {
    char host[PS_URL_HOST_MAX + 16];
    uint16_t default_port = url->tls ? 443u : 80u;
    const char *auth = token != NULL && token[0] != '\0' ? token : NULL;
    int written;
    if (content_type == NULL || body == NULL || strlen(body) != body_length ||
        !ps_http_safe_text(content_type, 64))
        return PS_ERR_INVALID;
    if (strchr(url->host, ':') != NULL) {
        if (url->port == default_port)
            snprintf(host, sizeof(host), "[%s]", url->host);
        else
            snprintf(host, sizeof(host), "[%s]:%u", url->host, (unsigned)url->port);
    } else if (url->port == default_port) {
        snprintf(host, sizeof(host), "%s", url->host);
    } else {
        snprintf(host, sizeof(host), "%s:%u", url->host, (unsigned)url->port);
    }
    if (auth != NULL) {
        written = snprintf(request, capacity,
                           "POST %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: picoscreen/%s\r\n"
                           "Accept: application/json\r\nContent-Type: %s\r\n"
                           "Content-Length: %zu\r\nAuthorization: Bearer %s\r\n"
                           "Connection: close\r\n\r\n%s",
                           path, host, PS_VERSION, content_type, body_length, auth, body);
    } else {
        written = snprintf(request, capacity,
                           "POST %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: picoscreen/%s\r\n"
                           "Accept: application/json\r\nContent-Type: %s\r\n"
                           "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
                           path, host, PS_VERSION, content_type, body_length, body);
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
    result = build_post(url, path, content_type, body, body_length, token, request, sizeof(request),
                        &length);
    if (result != PS_OK)
        return result;
    return start_job(job, url, timeouts, request, length);
}
short ps_http_async_events(const ps_http_async *job) {
    if (job == NULL)
        return 0;
    if (job->state == PS_HTTP_ASYNC_CONNECTING)
        return POLLOUT;
    if (job->state == PS_HTTP_ASYNC_HANDSHAKE)
        return job->tls.want_write ? POLLOUT : POLLIN;
    if (job->state == PS_HTTP_ASYNC_SENDING)
        return job->tls.active ? (job->tls.want_write ? POLLOUT : POLLIN) : POLLOUT;
    if (job->state == PS_HTTP_ASYNC_RECEIVING)
        return job->tls.active ? (job->tls.want_write ? POLLOUT : POLLIN) : POLLIN;
    return 0;
}
int64_t ps_http_async_deadline(const ps_http_async *job) {
    return job != NULL && job->state != PS_HTTP_ASYNC_IDLE ? job->deadline_ms : 0;
}
bool ps_http_async_active(const ps_http_async *job) {
    return job != NULL && job->state != PS_HTTP_ASYNC_IDLE;
}
ps_err_t ps_http_async_error(const ps_http_async *job) {
    return job != NULL ? job->error : PS_ERR_INVALID;
}
bool ps_http_async_step(ps_http_async *job, ps_http_response *response) {
    if (job == NULL || response == NULL)
        return true;
    if (!ps_http_async_active(job))
        return true;
    if (ps_now_ms() >= job->deadline_ms)
        return finish(job, PS_ERR_TIMEOUT);
    if (job->state == PS_HTTP_ASYNC_CONNECTING) {
        struct pollfd probe = {job->fd, POLLOUT, 0};
        ps_err_t connected;
        if (poll(&probe, 1, 0) <= 0)
            return false;
        connected = ps_http_finish_connect(job->fd);
        if (connected != PS_OK)
            return finish(job, connected);
        job->state = job->tls.active ? PS_HTTP_ASYNC_HANDSHAKE : PS_HTTP_ASYNC_SENDING;
    }
    if (job->state == PS_HTTP_ASYNC_HANDSHAKE) {
        bool want_write = false;
        ps_err_t handshake = ps_tls_handshake(&job->tls, &want_write);
        if (handshake == PS_ERR_INCOMPLETE) {
            job->tls.want_write = want_write;
            return false;
        }
        if (handshake != PS_OK)
            return finish(job, handshake);
        job->state = PS_HTTP_ASYNC_SENDING;
    }
    if (job->state == PS_HTTP_ASYNC_SENDING) {
        ssize_t sent = job->tls.active
                           ? ps_tls_write(&job->tls, job->request + job->request_sent,
                                          job->request_length - job->request_sent)
                           : send(job->fd, job->request + job->request_sent,
                                  job->request_length - job->request_sent, MSG_NOSIGNAL);
        if (sent < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                return false;
            return finish(job, PS_ERR_IO);
        }
        job->request_sent += (size_t)sent;
        if (job->request_sent < job->request_length)
            return false;
        job->state = PS_HTTP_ASYNC_RECEIVING;
    }
    if (job->state == PS_HTTP_ASYNC_RECEIVING)
        return receive_ready(job, response);
    return false;
}
void ps_http_async_abort(ps_http_async *job) {
    if (job == NULL)
        return;
    if (job->tls.active)
        ps_tls_close(&job->tls);
    if (job->fd >= 0)
        close(job->fd);
    ps_http_async_reset(job);
}
