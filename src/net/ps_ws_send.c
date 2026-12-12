/*
 * Purpose: Queues and flushes masked RFC 6455 client frames without blocking.
 * Ownership: Mutates only the caller's ps_ws socket state and counters.
 * Threading: Non-blocking; one owner drives all writes from one thread.
 * Lifetime: Fixed in-struct TX buffer; no allocation.
 * Related: net/ps_ws.h, net/ps_ws.c.
 */
#include "net/ps_ws.h"

#include <errno.h>
#include <string.h>
#include <sys/socket.h>

#include "core/ps_time.h"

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

static ps_err_t send_frame(ps_ws *ws, uint8_t opcode, const uint8_t *data, size_t length) {
    uint8_t header[14];
    uint64_t key;
    size_t header_length;
    size_t index;
    if (!ps_ws_is_open(ws) || (length > 0 && data == NULL) || length > PS_WS_MAX_SEND) {
        return PS_ERR_INVALID;
    }
    if (opcode >= 0x8u && length > PS_WS_MAX_CONTROL) {
        return PS_ERR_TOO_LARGE;
    }
    if (ps_ws_tx_pending(ws)) {
        return PS_ERR_INCOMPLETE;
    }
    key = ps_now_ms() >= 0 ? (uint64_t)ps_now_ms() : 0;
    key ^= ++ws->mask_counter * 0x9E3779B97F4A7C15ull;
    key ^= key >> 29;
    if (key == 0) {
        key = 0xA5A5A5A5u;
    }
    ws->key[0] = (char)(key & 0xFFu);
    ws->key[1] = (char)((key >> 8) & 0xFFu);
    ws->key[2] = (char)((key >> 16) & 0xFFu);
    ws->key[3] = (char)((key >> 24) & 0xFFu);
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
    if (ps_ws_flush(ws) != PS_OK) {
        return ws->state == PS_WS_FAILED ? PS_ERR_IO : PS_OK;
    }
    return PS_OK;
}

ps_err_t ps_ws_send_text(ps_ws *ws, const char *text, size_t length, uint32_t timeout_ms) {
    (void)timeout_ms;
    return send_frame(ws, 0x1u, (const uint8_t *)text, length);
}

ps_err_t ps_ws_send_ping(ps_ws *ws, uint32_t timeout_ms) {
    (void)timeout_ms;
    return send_frame(ws, 0x9u, NULL, 0);
}

ps_err_t ps_ws_send_pong(ps_ws *ws, const uint8_t *data, size_t length, uint32_t timeout_ms) {
    (void)timeout_ms;
    return send_frame(ws, 0xAu, data, length);
}

ps_err_t ps_ws_send_close(ps_ws *ws, uint16_t code, uint32_t timeout_ms) {
    uint8_t payload[2];
    (void)timeout_ms;
    payload[0] = (uint8_t)(code >> 8);
    payload[1] = (uint8_t)(code & 0xFFu);
    return send_frame(ws, 0x8u, payload, sizeof(payload));
}
