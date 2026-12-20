/*
 * Purpose: Builds and transmits bounded JSON-RPC requests on the live socket.
 * Ownership: Mutates only the caller's ps_session and its TX buffer.
 * Threading: Called from the single session owner thread.
 * Lifetime: Request text lives in the session TX buffer; no allocation.
 * Related: net/ps_session_internal.h, net/ps_ws_send.c.
 */
#include "net/ps_session_internal.h"

#include <stdio.h>
#include <string.h>

ps_err_t ps_session_send_request(ps_session *session, const char *method, const char *params) {
    return ps_session_send_request_id(session, method, params, NULL);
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
    written = snprintf(session->tx, sizeof(session->tx),
                       "{\"jsonrpc\":\"2.0\",\"id\":%u,\"method\":\"%s\"%s%s}", id, method,
                       params == NULL ? "" : ",\"params\":", params == NULL ? "" : params);
    if (written < 0 || (size_t)written >= sizeof(session->tx)) {
        return PS_ERR_TOO_LARGE;
    }
    ps_err_t error =
        ps_ws_send_text(&session->ws, session->tx, (size_t)written, session->timeouts.write_ms);
    /* Any pending frame here belongs to this request: the old frame was flushed above. */
    if (error != PS_OK && (error != PS_ERR_INCOMPLETE || !ps_ws_tx_pending(&session->ws))) {
        return error;
    }
    if (id_out != NULL) {
        *id_out = id;
    }
    session->pending_id = id;
    if (strcmp(method, "server.info") == 0) {
        session->pending = PS_SESSION_PENDING_SERVER;
    } else if (strcmp(method, "printer.info") == 0) {
        session->pending = PS_SESSION_PENDING_PRINTER;
    } else if (strcmp(method, "printer.objects.list") == 0) {
        session->pending = PS_SESSION_PENDING_OBJECTS;
    } else if (strcmp(method, "printer.objects.subscribe") == 0) {
        session->pending = PS_SESSION_PENDING_SUBSCRIBE;
    } else {
        session->pending = PS_SESSION_PENDING_NONE;
    }
    return PS_OK;
}
