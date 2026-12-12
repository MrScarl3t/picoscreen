/*
 * Purpose: Drives the bounded Moonraker WebSocket session and reconnect backoff.
 * Ownership: The caller owns ps_session; this file owns its socket lifecycle.
 * Threading: Single-owner; ps_session_step never spawns threads.
 * Lifetime: Fixed buffers only; snapshots are copied values.
 * Related: net/ps_session_parse.c, net/ps_ws.c.
 */
#include "net/ps_session_internal.h"

#include <stdio.h>
#include <string.h>

#include "core/ps_time.h"

static void set_state(ps_session *session, ps_session_state state) {
    session->state = state;
    session->status.state = state;
}

static void schedule_backoff(ps_session *session, int64_t now) {
    uint32_t delay = session->backoff_ms;
    if (delay < PS_SESSION_BACKOFF_MIN_MS) {
        delay = PS_SESSION_BACKOFF_MIN_MS;
    }
    session->status.backoff_ms = delay;
    session->next_action_ms = now + (int64_t)delay;
    if (session->backoff_ms < PS_SESSION_BACKOFF_MAX_MS) {
        session->backoff_ms *= 2u;
        if (session->backoff_ms > PS_SESSION_BACKOFF_MAX_MS) {
            session->backoff_ms = PS_SESSION_BACKOFF_MAX_MS;
        }
    }
    set_state(session, PS_SESSION_BACKOFF);
}

ps_err_t ps_session_fail(ps_session *session, ps_err_t cause, const char *message, int64_t now) {
    if (session == NULL) {
        return PS_ERR_INVALID;
    }
    ps_ws_destroy(&session->ws);
    session->status.connected = false;
    session->status.stale = false;
    session->status.klippy_ready = false;
    session->status.reconnect_count++;
    session->awaiting_pong = false;
    session->pending = PS_SESSION_PENDING_NONE;
    session->pending_id = 0;
    session->discovery_deadline_ms = 0;
    if (message != NULL) {
        snprintf(session->status.error, sizeof(session->status.error), "%s", message);
    } else {
        session->status.error[0] = '\0';
    }
    schedule_backoff(session, now);
    return cause;
}

ps_err_t ps_session_send_request(ps_session *session, const char *method, const char *params) {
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
    return ps_ws_send_text(&session->ws, session->tx, (size_t)written, session->timeouts.write_ms);
}

static void start_connect(ps_session *session, int64_t now) {
    ps_err_t error;
    set_state(session, PS_SESSION_CONNECTING);
    session->status.connected = false;
    session->status.error[0] = '\0';
    error = ps_ws_open_start(&session->ws, &session->url, "/websocket", session->token,
                             &session->timeouts, now);
    if (error != PS_OK) {
        ps_session_fail(session, error, "websocket handshake failed", now);
        return;
    }
    session->discovery_deadline_ms = 0;
}

static void continue_connect(ps_session *session, int64_t now) {
    ps_err_t error = ps_ws_open_step(&session->ws, now);
    if (error == PS_ERR_INCOMPLETE) {
        return;
    }
    if (error != PS_OK) {
        ps_session_fail(session, error, "websocket handshake failed", now);
        return;
    }
    set_state(session, PS_SESSION_DISCOVERING);
    session->discovery_deadline_ms = now + (int64_t)PS_SESSION_DISCOVERY_MS;
    error = ps_session_send_request(session, "server.info", NULL);
    if (error != PS_OK) {
        ps_session_fail(session, error, "server.info send failed", now);
    }
}

static void keepalive(ps_session *session, int64_t now) {
    ps_err_t error;
    if (session->state != PS_SESSION_LIVE) {
        return;
    }
    if (session->awaiting_pong && now >= session->pong_deadline_ms) {
        ps_session_fail(session, PS_ERR_TIMEOUT, "pong timeout", now);
        return;
    }
    if (now - session->last_ping_ms < (int64_t)session->ping_interval_ms) {
        return;
    }
    if (ps_ws_tx_pending(&session->ws)) {
        return;
    }
    session->last_ping_ms = now;
    session->awaiting_pong = true;
    session->pong_deadline_ms = now + (int64_t)session->pong_timeout_ms;
    error = ps_ws_send_ping(&session->ws, session->timeouts.write_ms);
    if (error != PS_OK) {
        ps_session_fail(session, error, "ping send failed", now);
    }
}

static void drain(ps_session *session, int64_t now) {
    unsigned index;
    for (index = 0; index < 16; index++) {
        ps_ws_event event;
        ps_err_t error = ps_ws_read(&session->ws, &event);
        if (error == PS_ERR_INCOMPLETE) {
            return;
        }
        if (error != PS_OK) {
            ps_session_fail(session, error, "websocket read failed", now);
            return;
        }
        session->status.last_message_monotonic_ms = now;
        if (event.type == PS_WS_EVENT_TEXT) {
            error = ps_session_handle_text(session, event.data, event.length, now);
            if (error != PS_OK) {
                ps_session_fail(session, error, "invalid server message", now);
                return;
            }
        } else if (event.type == PS_WS_EVENT_PING) {
            error =
                ps_ws_send_pong(&session->ws, event.data, event.length, session->timeouts.write_ms);
            if (error != PS_OK && error != PS_ERR_INCOMPLETE) {
                ps_session_fail(session, error, "pong send failed", now);
                return;
            }
        } else if (event.type == PS_WS_EVENT_PONG) {
            session->awaiting_pong = false;
        } else if (event.type == PS_WS_EVENT_CLOSE) {
            uint16_t code = event.close_code == 0 ? 1000u : event.close_code;
            (void)ps_ws_send_close(&session->ws, code, 200u);
            ps_session_fail(session, PS_ERR_IO, "server closed connection", now);
            return;
        }
    }
}

void ps_session_init(ps_session *session) {
    if (session == NULL) {
        return;
    }
    memset(session, 0, sizeof(*session));
    ps_ws_init(&session->ws);
    ps_snapshot_init(&session->snapshot);
    session->snapshot.speed_factor = 1.0f;
    session->snapshot.flow_factor = 1.0f;
    session->state = PS_SESSION_DISCONNECTED;
    session->status.state = PS_SESSION_DISCONNECTED;
    session->backoff_ms = PS_SESSION_BACKOFF_MIN_MS;
    session->ping_interval_ms = PS_SESSION_PING_MS;
    session->pong_timeout_ms = PS_SESSION_PONG_MS;
    session->stale_ms = PS_SNAPSHOT_FRESH_MS;
}

ps_err_t ps_session_configure(ps_session *session, const char *url, const char *token,
                              const ps_http_timeouts *timeouts) {
    ps_err_t error;
    size_t length;
    if (session == NULL || url == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_url_parse(url, &session->url);
    if (error != PS_OK) {
        return error;
    }
    session->token[0] = '\0';
    if (token != NULL && token[0] != '\0') {
        length = strlen(token);
        if (length >= sizeof(session->token) || strchr(token, '\r') != NULL ||
            strchr(token, '\n') != NULL) {
            return PS_ERR_INVALID;
        }
        memcpy(session->token, token, length + 1);
    }
    if (timeouts != NULL) {
        session->timeouts = *timeouts;
    } else {
        ps_http_timeouts_default(&session->timeouts);
    }
    return PS_OK;
}

void ps_session_start(ps_session *session, int64_t now) {
    if (session == NULL) {
        return;
    }
    session->started = true;
    session->backoff_ms = PS_SESSION_BACKOFF_MIN_MS;
    session->status.backoff_ms = 0;
    session->next_action_ms = now;
    set_state(session, PS_SESSION_DISCONNECTED);
}

void ps_session_step(ps_session *session, int64_t now) {
    ps_err_t flushed;
    if (session == NULL || !session->started) {
        return;
    }
    if (session->state != PS_SESSION_CONNECTING) {
        flushed = ps_ws_flush(&session->ws);
        if (flushed != PS_OK && flushed != PS_ERR_INCOMPLETE) {
            ps_session_fail(session, flushed, "write failed", now);
            return;
        }
    }
    if (session->state == PS_SESSION_DISCONNECTED || session->state == PS_SESSION_BACKOFF) {
        if (now >= session->next_action_ms) {
            start_connect(session, now);
        }
        return;
    }
    if (session->state == PS_SESSION_CONNECTING) {
        continue_connect(session, now);
        return;
    }
    if (session->discovery_deadline_ms > 0 && now >= session->discovery_deadline_ms) {
        ps_session_fail(session, PS_ERR_TIMEOUT, "discovery timeout", now);
        return;
    }
    drain(session, now);
    if (session->state == PS_SESSION_LIVE) {
        (void)ps_session_update_staleness(session, now);
        keepalive(session, now);
    }
}

void ps_session_shutdown(ps_session *session) {
    if (session == NULL) {
        return;
    }
    session->started = false;
    if (ps_ws_is_open(&session->ws)) {
        (void)ps_ws_send_close(&session->ws, 1000u, 200u);
    }
    ps_ws_destroy(&session->ws);
    session->status.connected = false;
    session->status.stale = false;
    session->awaiting_pong = false;
    set_state(session, PS_SESSION_DISCONNECTED);
    session->next_action_ms = INT64_MAX;
}

const ps_session_status *ps_session_status_get(const ps_session *session) {
    return session == NULL ? NULL : &session->status;
}

const ps_snapshot *ps_session_snapshot_get(const ps_session *session) {
    return session == NULL ? NULL : &session->snapshot;
}
