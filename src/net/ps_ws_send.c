/*
 * Purpose: Queues and flushes masked RFC 6455 client frames without blocking.
 * Ownership: Mutates only the caller's ps_ws socket state and counters.
 * Threading: Non-blocking sockets with bounded poll deadlines; one owner thread.
 * Lifetime: Fixed in-struct TX buffer; no allocation.
 * Related: net/ps_ws.h, net/ps_ws.c.
 */
#include "net/ps_ws.h"

#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>

#include "core/ps_time.h"
#include "net/ps_ws_internal.h"

ps_err_t ps_ws_flush(ps_ws *ws) {
    if (ws == NULL) {
        return PS_ERR_INVALID;
    }
    while (ws->tx_pos < ws->tx_len) {
        ssize_t sent = send(ws->fd, ws->tx + ws->tx_pos, ws->tx_len - ws->tx_pos, MSG_NOSIGNAL);
        if (sent > 0) {
            ws->tx_pos += (size_t)sent;
            ws->bytes_out += (uint64_t)sent;
            continue;
        }
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return PS_ERR_INCOMPLETE;
        }
        ws->state = PS_WS_FAILED;
        return PS_ERR_IO;
    }
    return PS_OK;
}

bool ps_ws_tx_pending(const ps_ws *ws) {
    return ws != NULL && ws->tx_pos < ws->tx_len;
}

static ps_err_t flush_with_timeout(ps_ws *ws, uint32_t timeout_ms) {
    int64_t deadline = 0;
    bool bounded = timeout_ms > 0;
    if (ws == NULL) {
        return PS_ERR_INVALID;
    }
    if (bounded) {
        int64_t start = ps_now_ms();
        if (start < 0) {
            return PS_ERR_IO;
        }
        deadline = start + (int64_t)timeout_ms;
    }
    for (;;) {
        ps_err_t error = ps_ws_flush(ws);
        struct pollfd item;
        int64_t now;
        int64_t remaining;
        int ready;
        if (error != PS_ERR_INCOMPLETE) {
            return error;
        }
        if (!bounded) {
            return PS_ERR_INCOMPLETE;
        }
        now = ps_now_ms();
        if (now < 0) {
            return PS_ERR_IO;
        }
        if (now >= deadline) {
            return PS_ERR_TIMEOUT;
        }
        remaining = deadline - now;
        item.fd = ws->fd;
        item.events = POLLOUT;
        item.revents = 0;
        ready = poll(&item, 1, remaining > INT_MAX ? INT_MAX : (int)remaining);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            ws->state = PS_WS_FAILED;
            return PS_ERR_IO;
        }
        if (ready == 0) {
            return PS_ERR_TIMEOUT;
        }
        if ((item.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0 && (item.revents & POLLOUT) == 0) {
            ws->state = PS_WS_FAILED;
            return PS_ERR_IO;
        }
    }
}

static ps_err_t send_frame(ps_ws *ws, uint8_t opcode, const uint8_t *data, size_t length,
                           uint32_t timeout_ms) {
    uint8_t header[14];
    uint8_t mask[4];
    size_t header_length;
    size_t index;
    ps_err_t error;
    if (!ps_ws_is_open(ws) || (length > 0 && data == NULL) || length > PS_WS_MAX_SEND) {
        return PS_ERR_INVALID;
    }
    if (opcode >= 0x8u && length > PS_WS_MAX_CONTROL) {
        return PS_ERR_TOO_LARGE;
    }
    if (ps_ws_tx_pending(ws)) {
        return PS_ERR_INCOMPLETE;
    }
    error = ps_ws_random_bytes(mask, sizeof(mask));
    if (error != PS_OK) {
        return error;
    }
    ws->key[0] = (char)mask[0];
    ws->key[1] = (char)mask[1];
    ws->key[2] = (char)mask[2];
    ws->key[3] = (char)mask[3];
    header[0] = (uint8_t)(0x80u | opcode);
    if (length < 126u) {
        header[1] = (uint8_t)(0x80u | length);
        header_length = 2;
    } else if (length <= 0xFFFFu) {
        header[1] = 0x80u | 126u;
        header[2] = (uint8_t)(length >> 8);
        header[3] = (uint8_t)(length & 0xFFu);
        header_length = 4;
    } else {
        header[1] = 0x80u | 127u;
        for (index = 0; index < 8; index++) {
            header[2 + index] = (uint8_t)((uint64_t)length >> (8 * (7 - index)));
        }
        header_length = 10;
    }
    memcpy(header + header_length, ws->key, 4);
    header_length += 4;
    memcpy(ws->tx, header, header_length);
    for (index = 0; index < length; index++) {
        ws->tx[header_length + index] = data[index] ^ (uint8_t)ws->key[index & 3u];
    }
    ws->tx_len = header_length + length;
    ws->tx_pos = 0;
    ws->frames_out++;
    error = flush_with_timeout(ws, timeout_ms);
    if (error != PS_OK) {
        return error;
    }
    return PS_OK;
}

ps_err_t ps_ws_send_text(ps_ws *ws, const char *text, size_t length, uint32_t timeout_ms) {
    return send_frame(ws, 0x1u, (const uint8_t *)text, length, timeout_ms);
}

ps_err_t ps_ws_send_ping(ps_ws *ws, uint32_t timeout_ms) {
    return send_frame(ws, 0x9u, NULL, 0, timeout_ms);
}

ps_err_t ps_ws_send_pong(ps_ws *ws, const uint8_t *data, size_t length, uint32_t timeout_ms) {
    return send_frame(ws, 0xAu, data, length, timeout_ms);
}

ps_err_t ps_ws_send_close(ps_ws *ws, uint16_t code, uint32_t timeout_ms) {
    uint8_t payload[2];
    payload[0] = (uint8_t)(code >> 8);
    payload[1] = (uint8_t)(code & 0xFFu);
    return send_frame(ws, 0x8u, payload, sizeof(payload), timeout_ms);
}
