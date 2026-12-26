/*
 * Purpose: Initializes and configures session state, and exposes its cached models.
 * Ownership: Mutates only the caller's session and console buffer.
 * Threading: Single session owner thread.
 * Lifetime: Session owns fixed buffers; console seed JSON is released on return.
 * Related: net/ps_session.c, net/ps_session_internal.h.
 */
#include "net/ps_session_internal.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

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
    memset(&session->calibration, 0, sizeof(session->calibration));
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
    session->tx_deadline_ms = 0;
    session->backoff_ms = PS_SESSION_BACKOFF_MIN_MS;
    session->next_id = 0;
    session->pending_id = 0;
    session->pending = PS_SESSION_PENDING_NONE;
    session->deferred = PS_SESSION_PENDING_NONE;
    session->pong_pending = false;
    session->pong_length = 0;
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
    session->cmd_completion_tag = 0;
    session->command_completed = NULL;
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
    char *entry = session->console[session->console_head];
    bool truncated = length >= PS_SESSION_CONSOLE_WIDTH;
    static const char ellipsis[] = "...";
    if (truncated) {
        length = PS_SESSION_CONSOLE_WIDTH - sizeof(ellipsis);
        /* Back up to a UTF-8 code point boundary before adding the marker. */
        while (length > 0 && ((unsigned char)line[length] & 0xc0u) == 0x80u)
            length--;
    }
    memcpy(entry, line, length);
    if (truncated)
        memcpy(entry + length, ellipsis, sizeof(ellipsis));
    else
        entry[length] = '\0';
    session->console_head = (session->console_head + 1u) % PS_SESSION_CONSOLE_LINES;
    if (session->console_count < PS_SESSION_CONSOLE_LINES) {
        session->console_count++;
    }
    session->console_seq++;
}

ps_err_t ps_session_configure(ps_session *session, const char *url, const char *token,
                              const ps_http_timeouts *timeouts) {
    ps_err_t error;
    ps_url parsed;
    if (session == NULL || url == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_url_parse(url, &parsed);
    if (error != PS_OK) {
        return error;
    }
    /* WebSocket transport is plaintext ws:// only; never downgrade TLS URLs. */
    if (parsed.tls) {
        return PS_ERR_UNSUPPORTED;
    }
    if (!ps_http_token_valid(token, sizeof(session->token)))
        return PS_ERR_INVALID;
    session->url = parsed;
    memmove(session->token, token == NULL ? "" : token, token == NULL ? 1 : strlen(token) + 1);
    if (timeouts != NULL) {
        session->timeouts = *timeouts;
    } else {
        ps_http_timeouts_default(&session->timeouts);
    }
    return PS_OK;
}

const ps_session_status *ps_session_status_get(const ps_session *session) {
    return session == NULL ? NULL : &session->status;
}

const ps_snapshot *ps_session_snapshot_get(const ps_session *session) {
    return session == NULL ? NULL : &session->snapshot;
}

void ps_session_seed_gcode_store(ps_session *session, const char *json, size_t length) {
    ps_json_doc document;
    yyjson_val *result;
    yyjson_val *responses;
    size_t index;
    size_t total;
    if (session == NULL || json == NULL || length == 0) {
        return;
    }
    if (ps_json_parse((char *)json, length, session->arena, sizeof(session->arena), &document) !=
        PS_OK) {
        return;
    }
    result = yyjson_obj_get(document.root, "result");
    responses = yyjson_is_obj(result) ? yyjson_obj_get(result, "responses") : NULL;
    if (!yyjson_is_arr(responses) && yyjson_is_obj(result))
        responses = yyjson_obj_get(result, "gcode_store");
    if (yyjson_is_arr(responses)) {
        yyjson_val *item;
        yyjson_arr_foreach(responses, index, total, item) {
            if (yyjson_is_obj(item))
                item = yyjson_obj_get(item, "message");
            if (yyjson_is_str(item))
                ps_session_console_push(session, yyjson_get_str(item));
        }
    }
    ps_json_release(&document);
}

/* Slices the "kinematics:" line out of a printer.cfg body and normalises it. */
void ps_session_set_kinematics(ps_session *session, const char *cfg, size_t len) {
    static const char *const keys[] = {"corexy", "corexz", "cartesian", "delta", "polar"};
    static const char *const names[] = {"CoreXY", "CoreXZ", "Cartesian", "Delta", "Polar"};
    const char *line = cfg;
    const char *end = cfg ? cfg + len : NULL;
    if (!session)
        return;
    session->kinematics[0] = '\0';
    if (!cfg || len == 0)
        return;
    while (line && line < end) {
        const char *eol = memchr(line, '\n', (size_t)(end - line));
        const char *stop = eol ? eol : end;
        if ((size_t)(stop - line) > 11 && strncasecmp(line, "kinematics", 10) == 0 &&
            (line[10] == ':' || line[10] == ' ' || line[10] == '\t')) {
            const char *value = line + 10;
            size_t span;
            while (value < stop && (*value == ':' || *value == ' ' || *value == '\t'))
                value++;
            const char *comment = memchr(value, '#', (size_t)(stop - value));
            if (comment != NULL)
                stop = comment;
            while (stop > value && (stop[-1] == ' ' || stop[-1] == '\t' || stop[-1] == '\r'))
                stop--;
            span = (size_t)(stop - value);
            for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
                size_t key_len = strlen(keys[k]);
                if (span == key_len && strncasecmp(value, keys[k], key_len) == 0) {
                    snprintf(session->kinematics, sizeof(session->kinematics), "%s", names[k]);
                    return;
                }
            }
        }
        line = eol ? eol + 1 : end;
    }
}
