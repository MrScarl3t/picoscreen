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
    session->deferred = PS_SESSION_PENDING_NONE;
    session->pong_pending = false;
    session->tx_deadline_ms = 0;
    session->discovery_deadline_ms = 0;
    ps_session_cmd_fail(session);
    if (message != NULL) {
        snprintf(session->status.error, sizeof(session->status.error), "%s", message);
    } else {
        session->status.error[0] = '\0';
    }
    if (session->auto_reconnect) {
        schedule_backoff(session, now);
    } else {
        session->backoff_ms = PS_SESSION_BACKOFF_MIN_MS;
        session->status.backoff_ms = 0;
        session->next_action_ms = INT64_MAX;
        set_state(session, PS_SESSION_DISCONNECTED);
    }
    return cause;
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
    if (session->awaiting_pong)
        return;
    if (now - session->last_ping_ms < (int64_t)session->ping_interval_ms) {
        return;
    }
    if (ps_ws_tx_pending(&session->ws)) {
        return;
    }
    session->last_ping_ms = now;
    session->awaiting_pong = true;
    session->pong_deadline_ms = now + (int64_t)session->pong_timeout_ms;
    error = ps_ws_send_ping(&session->ws, 0);
    if (error != PS_OK && error != PS_ERR_INCOMPLETE) {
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
            if (ps_ws_tx_pending(&session->ws)) {
                memcpy(session->pong_payload, event.data, event.length);
                session->pong_length = event.length;
                session->pong_pending = true;
                return;
            }
            error = ps_ws_send_pong(&session->ws, event.data, event.length, 0);
            if (error != PS_OK && error != PS_ERR_INCOMPLETE) {
                ps_session_fail(session, error, "pong send failed", now);
                return;
            }
        } else if (event.type == PS_WS_EVENT_PONG) {
            if (session->awaiting_pong && session->last_ping_ms > 0) {
                int64_t rtt = now - session->last_ping_ms;
                session->status.last_rtt_ms = rtt > 0 ? (uint32_t)rtt : 0;
            }
            session->awaiting_pong = false;
        } else if (event.type == PS_WS_EVENT_CLOSE) {
            uint16_t code = event.close_code == 0 ? 1000u : event.close_code;
            (void)ps_ws_send_close(&session->ws, code, 200u);
            ps_session_fail(session, PS_ERR_IO, "server closed connection", now);
            return;
        }
    }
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

static void track_tx_deadline(ps_session *session, int64_t now) {
    if (!ps_ws_tx_pending(&session->ws)) {
        session->tx_deadline_ms = 0;
    } else if (session->tx_deadline_ms == 0) {
        uint32_t timeout = session->timeouts.write_ms;
        session->tx_deadline_ms = now + (int64_t)(timeout > 0 ? timeout : PS_SESSION_PONG_MS);
    }
}

void ps_session_step(ps_session *session, int64_t now) {
    ps_err_t flushed;
    if (session == NULL || !session->started) {
        return;
    }
    if (session->state != PS_SESSION_CONNECTING) {
        track_tx_deadline(session, now);
        flushed = ps_ws_flush(&session->ws);
        if (flushed != PS_OK && flushed != PS_ERR_INCOMPLETE) {
            ps_session_fail(session, flushed, "write failed", now);
            return;
        }
        if (flushed == PS_ERR_INCOMPLETE && now >= session->tx_deadline_ms) {
            ps_session_fail(session, PS_ERR_TIMEOUT, "websocket write timeout", now);
            return;
        }
        track_tx_deadline(session, now);
    }
    if (session->state == PS_SESSION_DISCONNECTED || session->state == PS_SESSION_BACKOFF) {
        if (now >= session->next_action_ms) {
            start_connect(session, now);
        }
        return;
    }
    if (session->state == PS_SESSION_CONNECTING) {
        continue_connect(session, now);
        track_tx_deadline(session, now);
        return;
    }
    if (session->discovery_deadline_ms > 0 && now >= session->discovery_deadline_ms) {
        ps_session_fail(session, PS_ERR_TIMEOUT, "discovery timeout", now);
        return;
    }
    if (session->pong_pending && !ps_ws_tx_pending(&session->ws)) {
        flushed = ps_ws_send_pong(&session->ws, session->pong_payload, session->pong_length, 0);
        if (flushed != PS_OK && flushed != PS_ERR_INCOMPLETE) {
            ps_session_fail(session, flushed, "pong send failed", now);
            return;
        }
        session->pong_pending = false;
    }
    if (session->deferred != PS_SESSION_PENDING_NONE && !ps_ws_tx_pending(&session->ws)) {
        switch (session->deferred) {
        case PS_SESSION_PENDING_SERVER:
            flushed = ps_session_send_request(session, "server.info", NULL);
            break;
        case PS_SESSION_PENDING_PRINTER:
            flushed = ps_session_send_request(session, "printer.info", NULL);
            break;
        case PS_SESSION_PENDING_OBJECTS:
            flushed = ps_session_send_request(session, "printer.objects.list", NULL);
            break;
        case PS_SESSION_PENDING_SUBSCRIBE:
            flushed = ps_session_send_subscribe(session);
            break;
        default:
            flushed = PS_ERR_PROTOCOL;
        }
        if (flushed != PS_OK) {
            ps_session_fail(session, flushed, "discovery send failed", now);
            return;
        }
    }
    if (!session->pong_pending)
        drain(session, now);
    if (session->state == PS_SESSION_LIVE) {
        (void)ps_session_update_staleness(session, now);
        keepalive(session, now);
    }
    if (!session->pong_pending || session->cmd_state == PS_CMD_INFLIGHT)
        ps_session_cmd_step(session, now);
    track_tx_deadline(session, now);
}

void ps_session_shutdown(ps_session *session) {
    if (session == NULL) {
        return;
    }
    session->started = false;
    ps_session_cmd_fail(session);
    if (ps_ws_is_open(&session->ws)) {
        (void)ps_ws_send_close(&session->ws, 1000u, 200u);
    }
    ps_ws_destroy(&session->ws);
    session->status.connected = false;
    session->status.stale = false;
    session->awaiting_pong = false;
    session->pong_pending = false;
    session->tx_deadline_ms = 0;
    set_state(session, PS_SESSION_DISCONNECTED);
    session->next_action_ms = INT64_MAX;
}

void ps_session_reconnect(ps_session *session, int64_t now) {
    if (session == NULL || !session->started) {
        return;
    }
    (void)ps_session_fail(session, PS_ERR_IO, "manual reconnect", now);
    session->backoff_ms = PS_SESSION_BACKOFF_MIN_MS;
    session->status.backoff_ms = 0;
    session->next_action_ms = now;
    set_state(session, PS_SESSION_DISCONNECTED);
}

void ps_session_set_auto_reconnect(ps_session *session, bool auto_reconnect) {
    if (session != NULL) {
        session->auto_reconnect = auto_reconnect;
    }
}
