#include "net/ps_http.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_time.h"
#include "net/ps_http_internal.h"
#include "net/ps_tls.h"
#include "ps_build_config.h"

void ps_http_timeouts_default(ps_http_timeouts *timeouts) {
    if (timeouts != NULL) {
        timeouts->connect_ms = 2000;
        timeouts->write_ms = 2000;
        timeouts->read_ms = 3000;
        timeouts->total_ms = 6000;
    }
}

void ps_http_response_reset(ps_http_response *response) {
    if (response == NULL) {
        return;
    }
    response->status = 0;
    response->has_content_length = false;
    response->content_length = 0;
    response->body_length = 0;
    response->content_type[0] = '\0';
    response->body[0] = '\0';
}

bool ps_http_safe_text(const char *text, size_t capacity) {
    size_t length;
    if (text == NULL) {
        return true;
    }
    length = strlen(text);
    if (length >= capacity) {
        return false;
    }
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c <= ' ' || c == 127u)
            return false;
    }
    return true;
}

bool ps_http_token_valid(const char *token, size_t capacity) {
    if (token == NULL) {
        return true;
    }
    if (capacity == 0) {
        return false;
    }
    return ps_http_safe_text(token, capacity);
}

ps_err_t ps_http_build_request(const ps_url *url, const char *path, const char *token,
                               char *request, size_t capacity, size_t *length) {
    char host[PS_URL_HOST_MAX + 16];
    int written;
    const char *auth = "";
    uint16_t default_port = url->tls ? 443u : 80u;
    if (!ps_http_token_valid(token, PS_HTTP_MAX_TOKEN)) {
        return PS_ERR_INVALID;
    }
    if (strchr(url->host, ':') != NULL) {
        if (url->port == default_port) {
            snprintf(host, sizeof(host), "[%s]", url->host);
        } else {
            snprintf(host, sizeof(host), "[%s]:%u", url->host, (unsigned)url->port);
        }
    } else if (url->port == default_port) {
        snprintf(host, sizeof(host), "%s", url->host);
    } else {
        snprintf(host, sizeof(host), "%s:%u", url->host, (unsigned)url->port);
    }
    if (token != NULL && token[0] != '\0') {
        auth = token;
    }
    if (auth[0] != '\0') {
        written = snprintf(request, capacity,
                           "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: picoscreen/%s\r\n"
                           "Accept: application/json\r\nAuthorization: Bearer %s\r\n"
                           "Connection: close\r\n\r\n",
                           path, host, PS_VERSION, auth);
    } else {
        written = snprintf(request, capacity,
                           "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: picoscreen/%s\r\n"
                           "Accept: application/json\r\nConnection: close\r\n\r\n",
                           path, host, PS_VERSION);
    }
    if (written < 0 || (size_t)written >= capacity) {
        return PS_ERR_TOO_LARGE;
    }
    *length = (size_t)written;
    return PS_OK;
}

static ps_err_t send_request(int fd, ps_tls_conn *tls, const char *request, size_t length,
                             const ps_http_timeouts *timeouts, int64_t total_deadline) {
    size_t offset = 0;
    bool tls_active = tls != NULL && tls->active;
    while (offset < length) {
        ssize_t written = tls_active ? ps_tls_write(tls, request + offset, length - offset)
                                     : send(fd, request + offset, length - offset, MSG_NOSIGNAL);
        if (written > 0) {
            offset += (size_t)written;
            continue;
        }
        if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            int64_t deadline =
                ps_http_deadline_after(ps_now_ms(), timeouts->write_ms, total_deadline);
            short events = tls_active ? (tls->want_write ? POLLOUT : POLLIN) : POLLOUT;
            int ready = ps_http_poll_ready(fd, events, deadline);
            if (ready == 0) {
                return PS_ERR_TIMEOUT;
            }
            if (ready < 0) {
                return PS_ERR_IO;
            }
            continue;
        }
        return PS_ERR_IO;
    }
    return PS_OK;
}

static size_t find_header_end(const char *raw, size_t length) {
    size_t index;
    for (index = 0; index + 3 < length; index++) {
        if (raw[index] == '\r' && raw[index + 1] == '\n' && raw[index + 2] == '\r' &&
            raw[index + 3] == '\n') {
            return index + 4;
        }
    }
    return 0;
}

static ps_err_t copy_body(const char *body, size_t available, ps_http_response *response) {
    size_t length = available;
    if (response->has_content_length) {
        if (available < response->content_length) {
            return PS_ERR_IO;
        }
        length = response->content_length;
    }
    if (length > PS_HTTP_MAX_BODY) {
        return PS_ERR_TOO_LARGE;
    }
    memcpy(response->body, body, length);
    response->body[length] = '\0';
    response->body_length = length;
    return PS_OK;
}

ps_err_t ps_http_get(const ps_url *url, const char *path, const char *token,
                     const ps_http_timeouts *timeouts, ps_http_response *response) {
    ps_http_timeouts defaults;
    char request[PS_HTTP_MAX_REQUEST];
    size_t request_length = 0;
    char *raw;
    ps_http_chunk_cursor chunks = {0};
    size_t raw_length = 0;
    size_t header_length = 0;
    bool header_parsed = false;
    bool chunked = false;
    bool eof = false;
    bool complete = false;
    int fd = -1;
    int64_t total_deadline;
    ps_err_t result;
    ps_tls_conn tls;
    if (url == NULL || path == NULL || response == NULL) {
        return PS_ERR_INVALID;
    }
    if (timeouts == NULL) {
        ps_http_timeouts_default(&defaults);
        timeouts = &defaults;
    }
    if (path[0] != '/' || !ps_http_safe_text(path, PS_HTTP_MAX_PATH) ||
        !ps_http_safe_text(token, PS_HTTP_MAX_TOKEN)) {
        return PS_ERR_INVALID;
    }
    if (!ps_url_supported_host(url->host)) {
        return PS_ERR_UNSUPPORTED;
    }
    ps_http_response_reset(response);
    ps_tls_conn_init(&tls);
    total_deadline = ps_now_ms();
    if (total_deadline < 0)
        return PS_ERR_IO;
    total_deadline += (int64_t)timeouts->total_ms;
    raw = malloc(PS_HTTP_MAX_RAW);
    if (raw == NULL)
        return PS_ERR_NOMEM;
    result = ps_http_connect(url, timeouts, total_deadline, &fd, &tls);
    if (result != PS_OK) {
        free(raw);
        return result;
    }
    result = ps_http_build_request(url, path, token, request, sizeof(request), &request_length);
    if (result == PS_OK) {
        result = send_request(fd, &tls, request, request_length, timeouts, total_deadline);
    }
    while (result == PS_OK && !complete) {
        ssize_t received;
        int ready;
        int64_t deadline;
        if (eof) {
            break;
        }
        deadline = ps_http_deadline_after(ps_now_ms(), timeouts->read_ms, total_deadline);
        ready = ps_http_poll_ready(fd, url->tls ? (tls.want_write ? POLLOUT : POLLIN) : POLLIN,
                                   deadline);
        if (ready == 0) {
            result = PS_ERR_TIMEOUT;
            break;
        }
        if (ready < 0) {
            result = PS_ERR_IO;
            break;
        }
        received = url->tls ? ps_tls_read(&tls, raw + raw_length, PS_HTTP_MAX_RAW - raw_length)
                            : recv(fd, raw + raw_length, PS_HTTP_MAX_RAW - raw_length, 0);
        if (received == 0) {
            eof = true;
        } else if (received < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                continue;
            }
            result = PS_ERR_IO;
            break;
        } else {
            raw_length += (size_t)received;
        }
        if (!header_parsed) {
            size_t found = find_header_end(raw, raw_length);
            if (found == 0) {
                if (raw_length > PS_HTTP_MAX_HEADER || eof) {
                    result = eof ? PS_ERR_IO : PS_ERR_TOO_LARGE;
                }
                continue;
            }
            if (found > PS_HTTP_MAX_HEADER) {
                result = PS_ERR_TOO_LARGE;
                break;
            }
            header_length = found;
            result = ps_http_parse_headers(raw, header_length, response, &chunked);
            header_parsed = result == PS_OK;
            if (result != PS_OK) {
                break;
            }
        }
        if (header_parsed && chunked) {
            ps_err_t decoded =
                ps_http_read_chunks(&chunks, raw + header_length, raw_length - header_length, NULL);
            if (decoded == PS_OK) {
                complete = true;
            } else if (decoded != PS_ERR_INCOMPLETE) {
                result = decoded;
                break;
            }
        } else if (header_parsed && response->has_content_length &&
                   raw_length - header_length >= response->content_length) {
            complete = true;
        }
        if (!complete && raw_length == PS_HTTP_MAX_RAW) {
            result = PS_ERR_TOO_LARGE;
            break;
        }
    }
    if (result == PS_OK && !header_parsed) {
        result = PS_ERR_PROTOCOL;
    }
    if (result == PS_OK) {
        if (chunked) {
            result = complete ? ps_http_decode_chunked(raw + header_length,
                                                       raw_length - header_length, response)
                              : PS_ERR_PROTOCOL;
        } else {
            result = copy_body(raw + header_length, raw_length - header_length, response);
        }
    }
    free(raw);
    if (url->tls) {
        ps_tls_close(&tls);
    }
    if (fd >= 0) {
        close(fd);
    }
    if (result != PS_OK) {
        return result;
    }
    if (response->status == 401 || response->status == 403) {
        return PS_ERR_AUTH;
    }
    if (response->status < 200 || response->status >= 300) {
        return PS_ERR_HTTP;
    }
    return PS_OK;
}
