/*
 * Purpose: Runs one HTTP GET/POST without blocking the single poll() loop.
 * Ownership: Owns its socket only; the response belongs to the caller.
 * Threading: Single-threaded; one job per descriptor at a time.
 * Lifetime: Raw buffer is heap-allocated while active; abort/complete closes the socket.
 * Related: net/ps_http_async.h, net/ps_http_internal.h.
 */
#include "net/ps_http_async.h"
#include "core/ps_time.h"
#include "net/ps_http_internal.h"
#include "net/ps_tls.h"
#include <errno.h>
#include <poll.h>
#include <stdlib.h>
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
static ps_err_t finish_body(ps_http_async *job, ps_http_response *response, char *raw, size_t limit,
                            bool eof) {
    char *body = raw + job->header_length;
    char *output = raw == job->raw ? response->body : body;
    size_t available = job->raw_length - job->header_length;
    if (job->chunked) {
        bool buffered = output == body;
        ps_err_t result =
            ps_http_read_chunks(&job->chunks, body, available, buffered ? output : NULL, limit);
        if (result != PS_OK)
            return eof && result == PS_ERR_INCOMPLETE ? PS_ERR_IO : result;
        if (buffered)
            response->body_length = job->chunks.output_length;
        else if ((result = ps_http_decode_chunked(body, available, response)) != PS_OK)
            return result;
    } else {
        /* EOF delimits responses without either framing header. */
        size_t length = response->has_content_length ? response->content_length : available;
        if (length > limit)
            return PS_ERR_TOO_LARGE;
        if (!response->has_content_length && !eof)
            return PS_ERR_INCOMPLETE;
        if (available < length)
            return eof ? PS_ERR_IO : PS_ERR_INCOMPLETE;
        if (output != body)
            memcpy(output, body, length);
        output[length] = '\0';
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
    if (job->fd > 0)
        close(job->fd);
    job->fd = -1;
    job->state = PS_HTTP_ASYNC_IDLE;
    job->error = error;
    free(job->raw);
    job->raw = NULL;
    memset(job->request, 0, sizeof(job->request));
    return true;
}
static ps_err_t read_prefix(ps_http_async *job, ps_http_response *response, char *raw, size_t limit,
                            ps_http_prefix_reader reader, void *ctx) {
    if (response->status != 200)
        return PS_ERR_HTTP;
    char *body = raw + job->header_length;
    size_t available = job->raw_length - job->header_length;
    bool complete = false;
    if (job->chunked) {
        ps_err_t error = ps_http_read_chunk_prefix(&job->chunks, body, available, limit);
        if (error != PS_OK && error != PS_ERR_INCOMPLETE)
            return error;
        available = job->chunks.output_length;
        complete = error == PS_OK;
    } else if (response->has_content_length && available >= response->content_length) {
        available = response->content_length;
        complete = true;
    }
    if (available > limit)
        available = limit;
    ps_err_t error = reader(response, body, available, ctx);
    if (error == PS_ERR_INCOMPLETE) {
        if (complete)
            return PS_ERR_PROTOCOL;
        if (available == limit)
            return PS_ERR_TOO_LARGE;
    }
    return error;
}
static bool receive_ready(ps_http_async *job, ps_http_response *response, char *raw,
                          size_t capacity, ps_http_prefix_reader reader, void *ctx) {
    size_t limit = capacity - PS_HTTP_MAX_HEADER - 2u;
    if (job->header_ready)
        memcpy(response, job->response_header, sizeof(job->response_header));
    for (;;) {
        ssize_t received;
        ps_err_t parsed;
        if (job->raw_length >= capacity)
            return finish(job, PS_ERR_TOO_LARGE);
        received = job->tls.active
                       ? ps_tls_read(&job->tls, raw + job->raw_length, capacity - job->raw_length)
                       : recv(job->fd, raw + job->raw_length, capacity - job->raw_length, 0);
        if (received == 0)
            return finish(job, job->header_ready && !reader
                                   ? finish_body(job, response, raw, limit, true)
                                   : PS_ERR_PROTOCOL);
        if (received < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                return false;
            return finish(job, PS_ERR_IO);
        }
        job->raw_length += (size_t)received;
        if (!job->header_ready) {
            job->header_length = header_end(raw, job->raw_length);
            if (job->header_length > PS_HTTP_MAX_HEADER ||
                (job->header_length == 0 && job->raw_length >= PS_HTTP_MAX_HEADER))
                return finish(job, PS_ERR_TOO_LARGE);
            if (job->header_length == 0)
                continue;
            ps_http_response_reset(response);
            parsed = ps_http_parse_headers(raw, job->header_length, response, &job->chunked, limit);
            if (parsed != PS_OK)
                return finish(job, parsed);
            memcpy(job->response_header, response, sizeof(job->response_header));
            job->header_ready = true;
            if (response->status == 401 || response->status == 403)
                return finish(job, PS_ERR_AUTH);
        }
        parsed = reader ? read_prefix(job, response, raw, limit, reader, ctx)
                        : finish_body(job, response, raw, limit, false);
        if (parsed != PS_ERR_INCOMPLETE)
            return finish(job, parsed);
    }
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
static bool step(ps_http_async *job, ps_http_response *response, char *raw, size_t capacity,
                 ps_http_prefix_reader reader, void *ctx) {
    if (job == NULL || response == NULL)
        return true;
    if (!ps_http_async_active(job))
        return true;
    if (ps_now_ms() >= job->deadline_ms)
        return finish(job, PS_ERR_TIMEOUT);
    if (job->state == PS_HTTP_ASYNC_CONNECTING) {
        struct pollfd probe = {job->fd, POLLOUT, 0};
        ps_err_t connected;
        int ready = poll(&probe, 1, 0);
        if (ready < 0 && errno != EINTR)
            return finish(job, PS_ERR_IO);
        if (ready <= 0)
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
    while (job->state == PS_HTTP_ASYNC_SENDING) {
        bool header = job->request_sent < job->request_length;
        size_t *offset = header ? &job->request_sent : &job->post_sent;
        size_t length = header ? job->request_length : job->post_length;
        const char *data = header ? job->request : job->raw;
        if (*offset == length) {
            job->state = PS_HTTP_ASYNC_RECEIVING;
            break;
        }
        if (data == NULL)
            return finish(job, PS_ERR_IO);
        ssize_t sent = job->tls.active
                           ? ps_tls_write(&job->tls, data + *offset, length - *offset)
                           : send(job->fd, data + *offset, length - *offset, MSG_NOSIGNAL);
        if (sent < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                return false;
            return finish(job, PS_ERR_IO);
        }
        if (sent == 0)
            return finish(job, PS_ERR_IO);
        *offset += (size_t)sent;
        if (*offset < length)
            return false;
    }
    if (job->state == PS_HTTP_ASYNC_RECEIVING) {
        if (raw == NULL) {
            job->raw = malloc(PS_HTTP_MAX_RAW);
            if (job->raw == NULL)
                return finish(job, PS_ERR_NOMEM);
            raw = job->raw;
        }
        return receive_ready(job, response, raw, capacity, reader, ctx);
    }
    return false;
}

bool ps_http_async_step(ps_http_async *job, ps_http_response *response) {
    if (job == NULL || !ps_http_async_active(job))
        return true;
    if (response == NULL)
        return finish(job, PS_ERR_INVALID);
    return step(job, response, job->raw, PS_HTTP_MAX_RAW, NULL, NULL);
}

bool ps_http_async_step_buffered(ps_http_async *job, ps_http_response *response, char *buffer,
                                 size_t capacity, const char **body) {
    if (job == NULL) {
        if (body != NULL)
            *body = NULL;
        return true;
    }
    if (!ps_http_async_active(job)) {
        if (body != NULL)
            *body = NULL;
        return true;
    }
    if (body == NULL)
        return finish(job, PS_ERR_INVALID);
    *body = NULL;
    if (response == NULL || buffer == NULL || capacity <= PS_HTTP_MAX_HEADER + 2u)
        return finish(job, PS_ERR_INVALID);
    if (!step(job, response, buffer, capacity, NULL, NULL))
        return false;
    if (job->error == PS_OK)
        *body = buffer + job->header_length;
    return true;
}

bool ps_http_async_step_prefix(ps_http_async *job, ps_http_response *response, char *buffer,
                               size_t capacity, ps_http_prefix_reader reader, void *ctx) {
    if (job == NULL || !ps_http_async_active(job))
        return true;
    if (response == NULL || buffer == NULL || capacity <= PS_HTTP_MAX_HEADER + 2u || !reader)
        return finish(job, PS_ERR_INVALID);
    return step(job, response, buffer, capacity, reader, ctx);
}
