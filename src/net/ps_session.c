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

void ps_session_init(ps_session *session) {
    if (session == NULL) {
        return;
    }
    session->url.host[0] = '\0';
    session->url.port = 0;
    session->url.tls = false;
    session->token[0] = '\0';
    session->timeouts.connect_ms = 0;
    session->timeouts.write_ms = 0;
    session->timeouts.read_ms = 0;
    session->timeouts.total_ms = 0;
    session->state = PS_SESSION_DISCONNECTED;
    ps_ws_init(&session->ws);
    ps_snapshot_init(&session->snapshot);
    session->snapshot.speed_factor = 1.0f;
    session->snapshot.flow_factor = 1.0f;
    session->capabilities.flags = 0;
    session->capabilities.object_count = 0;
    session->capabilities.truncated = false;
    session->capabilities.objects[0][0] = '\0';
    session->server.moonraker_version[0] = '\0';
    session->server.klippy_version[0] = '\0';
    session->server.klippy_state[0] = '\0';
    session->server.api_version[0] = '\0';
    session->server.hostname[0] = '\0';
    session->server.state_message[0] = '\0';
    session->server.warning[0] = '\0';
    session->server.app_name[0] = '\0';
    session->server.software_version[0] = '\0';
    session->server.mcu_app[0] = '\0';
    session->server.firmware = PS_FIRMWARE_UNKNOWN;
    session->server.app = PS_APP_KIND_UNKNOWN;
    session->server.has_warnings = false;
    session->server.has_failed_components = false;
    session->server.has_job_queue = false;
    session->server.has_history = false;
    session->server.has_spoolman = false;
    session->server.has_power = false;
    session->server.has_update = false;
    session->server.has_camera = false;
    session->printer.host[0] = '\0';
    session->printer.port = 0;
    session->printer.name[0] = '\0';
    session->status.state = PS_SESSION_DISCONNECTED;
    session->status.connected = false;
    session->status.stale = false;
    session->status.klippy_ready = false;
    session->status.backoff_ms = 0;
    session->status.reconnect_count = 0;
    session->status.last_rtt_ms = 0;
    session->status.protocol_errors = 0;
    session->status.last_message_monotonic_ms = 0;
    session->status.last_status_monotonic_ms = 0;
    session->status.eventtime_s = 0.0;
    session->status.sequence = 0;
    session->status.command_state = PS_CMD_IDLE;
    session->status.command_result = PS_OK;
    session->status.accepted_commands = 0;
    session->status.rejected_commands = 0;
    session->status.error[0] = '\0';
    session->console_head = 0;
    session->console_count = 0;
    session->console_seq = 0;
    session->kinematics[0] = '\0';
    session->next_action_ms = 0;
    session->discovery_deadline_ms = 0;
    session->last_ping_ms = 0;
    session->pong_deadline_ms = 0;
    session->backoff_ms = PS_SESSION_BACKOFF_MIN_MS;
    session->next_id = 0;
    session->pending_id = 0;
    session->pending = PS_SESSION_PENDING_NONE;
    session->awaiting_pong = false;
    session->started = false;
    session->auto_reconnect = true;
    session->ping_interval_ms = PS_SESSION_PING_MS;
    session->pong_timeout_ms = PS_SESSION_PONG_MS;
    session->stale_ms = PS_SNAPSHOT_FRESH_MS;
    session->generation = 0;
    session->control_enabled = false;
    session->dirty = 0;
    session->cmd_state = PS_CMD_IDLE;
    session->cmd_id = 0;
    session->cmd_deadline_ms = 0;
    session->cmd_result = PS_OK;
    session->gate.session_gen = 0;
    session->gate.accepted_gen = 0;
    session->cmd_queue_count = 0;
}

void ps_session_console_push(ps_session *session, const char *line) {
    size_t length;
    if (session == NULL || line == NULL) {
        return;
    }
    length = strlen(line);
    while (length > 0 &&
           (line[length - 1] == '\n' || line[length - 1] == '\r' || line[length - 1] == ' ')) {
        length--;
    }
    if (length == 0) {
        return;
    }
    if (length >= PS_SESSION_CONSOLE_WIDTH) {
        length = PS_SESSION_CONSOLE_WIDTH - 1;
    }
    memcpy(session->console[session->console_head], line, length);
    session->console[session->console_head][length] = '\0';
    session->console_head = (session->console_head + 1u) % PS_SESSION_CONSOLE_LINES;
    if (session->console_count < PS_SESSION_CONSOLE_LINES) {
        session->console_count++;
    }
    session->console_seq++;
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
    /* WebSocket transport is plaintext ws:// only; never downgrade TLS URLs. */
    if (session->url.tls) {
        return PS_ERR_UNSUPPORTED;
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
    ps_session_cmd_step(session, now);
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

const ps_session_status *ps_session_status_get(const ps_session *session) {
    return session == NULL ? NULL : &session->status;
}

const ps_snapshot *ps_session_snapshot_get(const ps_session *session) {
    return session == NULL ? NULL : &session->snapshot;
}

void ps_session_seed_gcode_store(ps_session *session, const char *json, size_t length) {
    yyjson_doc *document;
    yyjson_val *root;
    yyjson_val *result;
    yyjson_val *responses;
    size_t index;
    size_t total;
    if (session == NULL || json == NULL || length == 0) {
        return;
    }
    document = yyjson_read(json, length, 0);
    if (document == NULL) {
        return;
    }
    root = yyjson_doc_get_root(document);
    result = yyjson_obj_get(root, "result");
    responses = yyjson_is_obj(result) ? yyjson_obj_get(result, "responses") : NULL;
    if (!yyjson_is_arr(responses) && yyjson_is_obj(result))
        responses = yyjson_obj_get(result, "gcode_store");
    if (yyjson_is_arr(responses)) {
        total = yyjson_arr_size(responses);
        for (index = 0; index < total; index++) {
            yyjson_val *item = yyjson_arr_get(responses, index);
            if (yyjson_is_obj(item))
                item = yyjson_obj_get(item, "message");
            if (yyjson_is_str(item))
                ps_session_console_push(session, yyjson_get_str(item));
        }
    }
    yyjson_doc_free(document);
}

/* Slices the "kinematics:" line out of a printer.cfg body and normalises it. */
void ps_session_set_kinematics(ps_session *session, const char *cfg, size_t len) {
    static const char *const keys[] = {"corexy", "corexz", "cartesian", "delta", "polar"};
    static const char *const names[] = {"CoreXY", "CoreXZ", "Cartesian", "Delta", "Polar"};
    const char *line = cfg;
    const char *end = cfg ? cfg + len : NULL;
    if (!session || !cfg || len == 0 || session->kinematics[0])
        return;
    while (line && line < end) {
        const char *eol = memchr(line, '\n', (size_t)(end - line));
        const char *stop = eol ? eol : end;
        if ((size_t)(stop - line) > 11 && memcmp(line, "kinematics", 10) == 0) {
            const char *value = line + 10;
            size_t span;
            while (value < stop && (*value == ':' || *value == ' ' || *value == '\t'))
                value++;
            span = (size_t)(stop - value);
            for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
                size_t key_len = strlen(keys[k]);
                if (span >= key_len && memcmp(value, keys[k], key_len) == 0) {
                    snprintf(session->kinematics, sizeof(session->kinematics), "%s", names[k]);
                    return;
                }
            }
        }
        line = eol ? eol + 1 : end;
    }
}
