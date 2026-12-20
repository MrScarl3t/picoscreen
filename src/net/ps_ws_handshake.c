/*
 * Purpose: Drives the incremental non-blocking RFC 6455 HTTP Upgrade handshake.
 * Ownership: Mutates the caller's ps_ws and owns its transient socket.
 * Threading: One owner calls step from the poll loop; no call blocks on I/O.
 * Lifetime: Fixed buffers only; request/response live in ps_ws.
 * Related: net/ps_ws_connect.c, net/ps_ws_accept.c, net/ps_ws.c.
 */
#include "net/ps_ws.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "net/ps_ws_internal.h"

static bool safe_text(const char *text) {
    if (text == NULL)
        return true;
    while (*text) {
        unsigned char c = (unsigned char)*text++;
        if (c <= ' ' || c == 127u)
            return false;
    }
    return true;
}

static ps_err_t build_request(ps_ws *ws, const ps_url *url, const char *path, const char *token) {
    char host[PS_WS_ACCEPT_MAX * 3];
    uint8_t seed[16];
    ps_err_t error;
    int used;
    if (strchr(url->host, ':') != NULL) {
        if (url->port == 80) {
            snprintf(host, sizeof(host), "[%s]", url->host);
        } else {
            snprintf(host, sizeof(host), "[%s]:%u", url->host, (unsigned)url->port);
        }
    } else if (url->port == 80) {
        snprintf(host, sizeof(host), "%s", url->host);
    } else {
        snprintf(host, sizeof(host), "%s:%u", url->host, (unsigned)url->port);
    }
    error = ps_ws_random_bytes(seed, sizeof(seed));
    if (error != PS_OK) {
        return error;
    }
    ps_ws_base64_encode(seed, sizeof(seed), ws->key, sizeof(ws->key));
    used = snprintf(ws->request, sizeof(ws->request),
                    "GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\n"
                    "Connection: Upgrade\r\nSec-WebSocket-Key: %s\r\n"
                    "Sec-WebSocket-Version: 13\r\n",
                    path, host, ws->key);
    if (used < 0 || (size_t)used >= sizeof(ws->request) - 64) {
        return PS_ERR_TOO_LARGE;
    }
    if (token != NULL && token[0] != '\0') {
        int written = snprintf(ws->request + used, sizeof(ws->request) - (size_t)used,
                               "Authorization: Bearer %s\r\n", token);
        if (written < 0 || (size_t)written >= sizeof(ws->request) - (size_t)used) {
            return PS_ERR_TOO_LARGE;
        }
        used += written;
    }
    memcpy(ws->request + used, "\r\n", 3);
    used += 2;
    ws->request_len = (size_t)used;
    ws->request_sent = 0;
    return PS_OK;
}

static ps_err_t fail(ps_ws *ws, ps_err_t error) {
    if (ws->fd >= 0) {
        close(ws->fd);
        ws->fd = -1;
    }
    ws->state = PS_WS_FAILED;
    return error;
}

static int64_t stage_deadline(int64_t now, uint32_t timeout_ms, int64_t total) {
    int64_t value = now + (int64_t)timeout_ms;
    return value < total ? value : total;
}

ps_err_t ps_ws_open_start(ps_ws *ws, const ps_url *url, const char *path, const char *token,
                          const ps_http_timeouts *timeouts, int64_t now) {
    ps_http_timeouts defaults;
    ps_err_t error;
    const char *request_path = path == NULL || path[0] == '\0' ? "/websocket" : path;
    if (ws == NULL || url == NULL || request_path[0] != '/' || !safe_text(request_path) ||
        !safe_text(token)) {
        return PS_ERR_INVALID;
    }
    if (timeouts == NULL) {
        ps_http_timeouts_default(&defaults);
        timeouts = &defaults;
    }
    if (now < 0) {
        return PS_ERR_INVALID;
    }
    ps_ws_destroy(ws);
    if (url->tls) {
        return fail(ws, PS_ERR_UNSUPPORTED);
    }
    ws->timeouts = *timeouts;
    ws->handshake_deadline_ms = now + (int64_t)timeouts->total_ms;
    error = build_request(ws, url, request_path, token);
    if (error != PS_OK) {
        return fail(ws, error);
    }
    error = ps_ws_connect_start(url, &ws->fd);
    if (error == PS_OK) {
        ws->state = PS_WS_HANDSHAKING;
        ws->stage_deadline_ms = stage_deadline(now, timeouts->write_ms, ws->handshake_deadline_ms);
        return PS_OK;
    }
    if (error != PS_ERR_INCOMPLETE) {
        return fail(ws, error);
    }
    ws->state = PS_WS_CONNECTING;
    ws->stage_deadline_ms = stage_deadline(now, timeouts->connect_ms, ws->handshake_deadline_ms);
    return PS_OK;
}

ps_err_t ps_ws_open_step(ps_ws *ws, int64_t now) {
    if (ws == NULL || now < 0) {
        return PS_ERR_INVALID;
    }
    if (ws->state == PS_WS_OPEN) {
        return PS_OK;
    }
    if (ws->state != PS_WS_CONNECTING && ws->state != PS_WS_HANDSHAKING) {
        return PS_ERR_IO;
    }
    if (now >= ws->handshake_deadline_ms || now >= ws->stage_deadline_ms) {
        return fail(ws, PS_ERR_TIMEOUT);
    }
    if (ws->state == PS_WS_CONNECTING) {
        ps_err_t error = ps_ws_connect_poll(ws->fd);
        if (error == PS_ERR_INCOMPLETE) {
            return PS_ERR_INCOMPLETE;
        }
        if (error != PS_OK) {
            return fail(ws, error);
        }
        ws->state = PS_WS_HANDSHAKING;
        ws->stage_deadline_ms =
            stage_deadline(now, ws->timeouts.write_ms, ws->handshake_deadline_ms);
    }
    while (ws->request_sent < ws->request_len) {
        ssize_t sent = send(ws->fd, ws->request + ws->request_sent,
                            ws->request_len - ws->request_sent, MSG_NOSIGNAL);
        if (sent > 0) {
            ws->request_sent += (size_t)sent;
            ws->bytes_out += (uint64_t)sent;
            continue;
        }
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return PS_ERR_INCOMPLETE;
        }
        return fail(ws, PS_ERR_IO);
    }
    if (ws->request_sent == ws->request_len && !ws->read_stage) {
        ws->read_stage = true;
        ws->stage_deadline_ms =
            stage_deadline(now, ws->timeouts.read_ms, ws->handshake_deadline_ms);
    }
    for (;;) {
        char *end;
        ssize_t received;
        if (ws->header_rx_len + 1 >= sizeof(ws->header_rx)) {
            return fail(ws, PS_ERR_TOO_LARGE);
        }
        received = recv(ws->fd, ws->header_rx + ws->header_rx_len,
                        sizeof(ws->header_rx) - ws->header_rx_len - 1, 0);
        if (received > 0) {
            ws->header_rx_len += (size_t)received;
            ws->header_rx[ws->header_rx_len] = '\0';
            ws->bytes_in += (uint64_t)received;
        } else if (received == 0) {
            return fail(ws, PS_ERR_IO);
        } else if (errno == EINTR) {
            continue;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return PS_ERR_INCOMPLETE;
        } else {
            return fail(ws, PS_ERR_IO);
        }
        end = NULL;
        for (size_t i = 0; i + 4 <= ws->header_rx_len; i++) {
            if (ws->header_rx[i] == '\0')
                return fail(ws, PS_ERR_PROTOCOL);
            if (memcmp(ws->header_rx + i, "\r\n\r\n", 4) == 0) {
                end = ws->header_rx + i;
                break;
            }
        }
        if (end == NULL) {
            continue;
        }
        {
            size_t consumed = (size_t)(end + 4 - ws->header_rx);
            size_t leftover = ws->header_rx_len - consumed;
            _Static_assert(sizeof(ws->rx) >= sizeof(ws->header_rx),
                           "WebSocket receive buffer must fit leftover handshake data");
            if (leftover > 0) {
                memmove(ws->rx, ws->header_rx + consumed, leftover);
            }
            ws->rx_len = leftover;
            ws->rx_pos = 0;
            *end = '\0';
        }
        {
            ps_err_t error = ps_ws_validate_upgrade(ws->header_rx, ws->key);
            if (error != PS_OK) {
                return fail(ws, error);
            }
        }
        ws->state = PS_WS_OPEN;
        return PS_OK;
    }
}
