/*
 * Purpose: Implements a bounded RFC 6455 client codec over non-blocking POSIX sockets.
 * Ownership: Caller owns the ps_ws value; the codec owns only its socket and buffers.
 * Threading: One ps_ws instance is driven by one thread; no globals or worker threads.
 * Lifetime: Events point at internal buffers valid until the next ps_ws_read call.
 * Related: net/ps_http_connect.c, net/ps_session.h.
 *
 * Transport is plaintext ws:// over HTTP only. TLS/WSS is out of scope, so
 * TLS URLs are rejected with PS_ERR_UNSUPPORTED and PS_WS_FAILED (no socket).
 */
#ifndef PS_WS_H
#define PS_WS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "net/ps_http.h"
#include "net/ps_url.h"

#define PS_WS_MAX_MESSAGE (64u * 1024u)
#define PS_WS_MAX_HEADER 8192u
#define PS_WS_FRAME_HEADROOM 14u
#define PS_WS_MESSAGE_PADDING 8u
#define PS_WS_MAX_CONTROL 125u
#define PS_WS_MAX_SEND (16u * 1024u)
#define PS_WS_ACCEPT_MAX 32u

typedef enum ps_ws_state {
    PS_WS_CLOSED = 0,
    PS_WS_CONNECTING = 1,
    PS_WS_HANDSHAKING = 2,
    PS_WS_OPEN = 3,
    PS_WS_FAILED = 4
} ps_ws_state;

typedef enum ps_ws_event_type {
    PS_WS_EVENT_NONE = 0,
    PS_WS_EVENT_TEXT = 1,
    PS_WS_EVENT_BINARY = 2,
    PS_WS_EVENT_PING = 3,
    PS_WS_EVENT_PONG = 4,
    PS_WS_EVENT_CLOSE = 5
} ps_ws_event_type;

typedef struct ps_ws_event {
    ps_ws_event_type type;
    const uint8_t *data;
    size_t length;
    uint16_t close_code;
} ps_ws_event;

typedef struct ps_ws {
    /* -1 when closed; fd <= 0 is never opened by destroy or treated as open. */
    int fd;
    ps_ws_state state;
    uint8_t rx[PS_WS_MAX_HEADER];
    size_t rx_len;
    size_t rx_pos;
    uint8_t header[16];
    size_t header_have;
    size_t header_need;
    bool header_done;
    uint64_t payload_len;
    uint64_t payload_have;
    uint8_t opcode;
    bool fin;
    bool fragmented;
    uint8_t fragment_opcode;
    /* Upgrade headers and open-connection messages have disjoint lifetimes. */
    union {
        uint8_t message[PS_WS_MAX_MESSAGE + PS_WS_MESSAGE_PADDING];
        char header_rx[PS_WS_MAX_HEADER];
    };
    size_t message_len;
    uint8_t control[PS_WS_MAX_CONTROL];
    size_t control_len;
    uint8_t tx[PS_WS_MAX_SEND + PS_WS_FRAME_HEADROOM];
    size_t tx_len;
    size_t tx_pos;
    char key[32];
    size_t header_rx_len;
    char request[1024];
    size_t request_len;
    size_t request_sent;
    ps_http_timeouts timeouts;
    int64_t handshake_deadline_ms;
    int64_t stage_deadline_ms;
    bool read_stage;
    uint64_t frames_in;
    uint64_t frames_out;
    uint64_t bytes_in;
    uint64_t bytes_out;
} ps_ws;

void ps_ws_init(ps_ws *ws);
void ps_ws_destroy(ps_ws *ws);
bool ps_ws_is_open(const ps_ws *ws);

/* Starts the plaintext connect/Upgrade; TLS URLs fail with PS_ERR_UNSUPPORTED. */
ps_err_t ps_ws_open_start(ps_ws *ws, const ps_url *url, const char *path, const char *token,
                          const ps_http_timeouts *timeouts, int64_t now);

/* Advances the handshake; PS_ERR_INCOMPLETE means call again on the next poll tick. */
ps_err_t ps_ws_open_step(ps_ws *ws, int64_t now);

/* Reads at most one complete message; PS_ERR_INCOMPLETE means "try again later". */
ps_err_t ps_ws_read(ps_ws *ws, ps_ws_event *event);

/* INCOMPLETE/TIMEOUT may leave a frame queued: flush it or close the socket. */
ps_err_t ps_ws_send_text(ps_ws *ws, const char *text, size_t length, uint32_t timeout_ms);
ps_err_t ps_ws_send_ping(ps_ws *ws, uint32_t timeout_ms);
ps_err_t ps_ws_send_pong(ps_ws *ws, const uint8_t *data, size_t length, uint32_t timeout_ms);
ps_err_t ps_ws_send_close(ps_ws *ws, uint16_t code, uint32_t timeout_ms);

/* Flushes a queued frame without blocking; INCOMPLETE means retry next tick. */
ps_err_t ps_ws_flush(ps_ws *ws);
bool ps_ws_tx_pending(const ps_ws *ws);

/* Computes the Sec-WebSocket-Accept value; exposed for the loopback test server. */
ps_err_t ps_ws_accept_key(const char *key, char *out, size_t capacity);
void ps_ws_base64_encode(const uint8_t *input, size_t length, char *out, size_t capacity);

#endif /* PS_WS_H */
