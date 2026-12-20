/*
 * Purpose: Builds and transmits bounded JSON-RPC requests on the live socket.
 * Ownership: Mutates only the caller's ps_session and its TX buffer.
 * Threading: Called from the single session owner thread.
 * Lifetime: Request text is staged after WebSocket header space; no allocation.
 * Related: net/ps_session_internal.h, net/ps_ws_send.c.
 */
#include "net/ps_session_internal.h"

#include <stdio.h>
#include <string.h>

static ps_session_pending discovery_kind(const char *method) {
    if (strcmp(method, "server.info") == 0)
        return PS_SESSION_PENDING_SERVER;
    if (strcmp(method, "printer.info") == 0)
        return PS_SESSION_PENDING_PRINTER;
    if (strcmp(method, "printer.objects.list") == 0)
        return PS_SESSION_PENDING_OBJECTS;
    if (strcmp(method, "printer.objects.subscribe") == 0)
        return PS_SESSION_PENDING_SUBSCRIBE;
    return PS_SESSION_PENDING_NONE;
}

ps_err_t ps_session_send_request(ps_session *session, const char *method, const char *params) {
    ps_err_t error = ps_session_send_request_id(session, method, params, NULL);
    if (error == PS_ERR_INCOMPLETE && discovery_kind(method) != PS_SESSION_PENDING_NONE) {
        session->deferred = discovery_kind(method);
        session->pending_id = 0;
        session->pending = PS_SESSION_PENDING_NONE;
        return PS_OK;
    }
    return error;
}

ps_err_t ps_session_send_request_id(ps_session *session, const char *method, const char *params,
                                    uint32_t *id_out) {
    int written;
    uint32_t id;
    if (session == NULL || method == NULL || !ps_ws_is_open(&session->ws)) {
        return PS_ERR_INVALID;
    }
    if (ps_ws_tx_pending(&session->ws)) {
        ps_err_t pending = ps_ws_flush(&session->ws);
        if (pending == PS_ERR_INCOMPLETE) {
            return PS_ERR_INCOMPLETE;
        }
        if (pending != PS_OK) {
            return pending;
        }
    }
    id = ++session->next_id;
    /* The previous frame is fully flushed. Forward masking writes at or
     * before each source byte, so payload staging can share the TX array. */
    char *payload = (char *)session->ws.tx + PS_WS_FRAME_HEADROOM;
    written = snprintf(payload, PS_SESSION_TX_BYTES,
                       "{\"jsonrpc\":\"2.0\",\"id\":%u,\"method\":\"%s\"%s%s}", id, method,
                       params == NULL ? "" : ",\"params\":", params == NULL ? "" : params);
    if (written < 0 || (size_t)written >= PS_SESSION_TX_BYTES) {
        return PS_ERR_TOO_LARGE;
    }
    ps_err_t error = ps_ws_send_text(&session->ws, payload, (size_t)written, 0);
    /* Any pending frame here belongs to this request: the old frame was flushed above. */
    if (error != PS_OK && (error != PS_ERR_INCOMPLETE || !ps_ws_tx_pending(&session->ws))) {
        return error;
    }
    if (id_out != NULL) {
        *id_out = id;
    }
    if (id_out == NULL) {
        session->pending_id = id;
        session->pending = discovery_kind(method);
        session->deferred = PS_SESSION_PENDING_NONE;
    }
    return PS_OK;
}
