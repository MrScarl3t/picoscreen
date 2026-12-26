/*
 * Purpose: Handles Moonraker JSON-RPC discovery replies and subscription setup.
 * Ownership: Mutates only the caller's ps_session.
 * Threading: Called from the single session owner thread.
 * Lifetime: Parses into a caller-owned arena; no retained DOM trees.
 * Related: net/ps_session.c, net/ps_session_merge.c, net/ps_moonraker_parse.c.
 */
#include "net/ps_session_internal.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net/ps_moonraker_parse_internal.h"

static ps_err_t handle_result(ps_session *session, yyjson_val *root, int64_t now) {
    yyjson_val *result;
    ps_err_t error;
    if (!jsonrpc_envelope_ok(root) || yyjson_obj_get(root, "result") == NULL) {
        return PS_ERR_PROTOCOL;
    }
    result = yyjson_obj_get(root, "result");
    if (session->pending == PS_SESSION_PENDING_SERVER) {
        error = ps_parse_server_result(result, &session->server);
        if (error != PS_OK) {
            return error;
        }
        session->pending = PS_SESSION_PENDING_NONE;
        return ps_session_send_request(session, "printer.info", NULL);
    }
    if (session->pending == PS_SESSION_PENDING_PRINTER) {
        error = ps_parse_printer_result(result, &session->server, &session->printer);
        if (error != PS_OK) {
            return error;
        }
        snprintf(session->snapshot.printer.host, sizeof(session->snapshot.printer.host), "%s",
                 session->url.host);
        session->snapshot.printer.port = session->url.port;
        snprintf(session->snapshot.printer.name, sizeof(session->snapshot.printer.name), "%s",
                 session->printer.name);
        session->pending = PS_SESSION_PENDING_NONE;
        return ps_session_send_request(session, "printer.objects.list", NULL);
    }
    if (session->pending == PS_SESSION_PENDING_OBJECTS) {
        error = ps_parse_objects_result(result, &session->capabilities);
        if (error != PS_OK || session->capabilities.object_count == 0) {
            return error == PS_OK ? PS_ERR_PROTOCOL : error;
        }
        ps_capabilities_apply_server(&session->capabilities, &session->server);
        session->state = PS_SESSION_SUBSCRIBING;
        session->status.state = PS_SESSION_SUBSCRIBING;
        session->discovery_deadline_ms = now + (int64_t)PS_SESSION_DISCOVERY_MS;
        return ps_session_send_subscribe(session);
    }
    if (session->pending == PS_SESSION_PENDING_SUBSCRIBE) {
        yyjson_val *status = yyjson_is_obj(result) ? yyjson_obj_get(result, "status") : NULL;
        if (!yyjson_is_obj(status)) {
            return PS_ERR_PROTOCOL;
        }
        ps_session_merge_status(session, status, now);
        session->pending = PS_SESSION_PENDING_NONE;
        if (yyjson_obj_get(status, "webhooks") == NULL) {
            session->status.klippy_ready = true;
        }
        session->generation++;
        if (session->cmd_state == PS_CMD_UNCERTAIN) {
            session->cmd_state = PS_CMD_IDLE;
            session->status.command_state = PS_CMD_IDLE;
            session->cmd_result = PS_OK;
            session->status.command_result = PS_OK;
        }
        /* Reconcile any file changes missed while disconnected. */
        session->dirty |= PS_SESSION_DIRTY_FILES;
        session->state = PS_SESSION_LIVE;
        session->status.state = PS_SESSION_LIVE;
        session->status.connected = true;
        session->status.error[0] = '\0';
        session->backoff_ms = PS_SESSION_BACKOFF_MIN_MS;
        session->discovery_deadline_ms = 0;
        session->last_ping_ms = now;
        return PS_OK;
    }
    return PS_OK;
}

ps_err_t ps_session_handle_text(ps_session *session, const uint8_t *data, size_t length,
                                int64_t now) {
    ps_json_doc document;
    yyjson_val *root;
    yyjson_val *id;
    yyjson_val *method;
    ps_err_t error = PS_OK;
    if (session == NULL || data == NULL || length == 0 || length > PS_WS_MAX_MESSAGE) {
        return PS_ERR_PROTOCOL;
    }
    _Static_assert(PS_WS_MESSAGE_PADDING >= YYJSON_PADDING_SIZE, "missing JSON padding");
    if (data == session->ws.message)
        error = ps_json_parse_inplace((char *)session->ws.message, length, session->arena,
                                      sizeof(session->arena), &document);
    else
        error =
            ps_json_parse((char *)data, length, session->arena, sizeof(session->arena), &document);
    if (error != PS_OK) {
        session->status.protocol_errors++;
        return PS_OK;
    }
    root = document.root;
    if (!yyjson_is_obj(root)) {
        session->status.protocol_errors++;
        ps_json_release(&document);
        return PS_OK;
    }
    id = yyjson_obj_get(root, "id");
    method = yyjson_obj_get(root, "method");
    if (yyjson_is_uint(id) && yyjson_get_uint(id) > 0 && yyjson_get_uint(id) <= UINT32_MAX) {
        uint32_t reply_id = (uint32_t)yyjson_get_uint(id);
        if (ps_session_cmd_handle_result(session, reply_id, root)) {
            ps_json_release(&document);
            return PS_OK;
        }
        if (session->pending != PS_SESSION_PENDING_NONE && reply_id == session->pending_id) {
            session->pending_id = 0;
            error = handle_result(session, root, now);
        }
    } else if (yyjson_is_str(method)) {
        const char *name = yyjson_get_str(method);
        yyjson_val *params = yyjson_obj_get(root, "params");
        if (strcmp(name, "notify_status_update") == 0 && yyjson_is_arr(params) &&
            yyjson_arr_size(params) >= 1) {
            yyjson_val *eventtime = yyjson_arr_size(params) >= 2 ? yyjson_arr_get(params, 1) : NULL;
            if (yyjson_is_num(eventtime)) {
                session->status.eventtime_s = yyjson_get_num(eventtime);
            }
            ps_session_merge_status(session, yyjson_arr_get(params, 0), now);
            session->status.last_message_monotonic_ms = now;
        } else if (strcmp(name, "notify_gcode_response") == 0 && yyjson_is_arr(params) &&
                   yyjson_arr_size(params) >= 1) {
            yyjson_val *entry = yyjson_arr_get(params, 0);
            if (yyjson_is_arr(entry)) {
                size_t count = yyjson_arr_size(entry);
                for (size_t i = 0; i < count; i++) {
                    yyjson_val *item = yyjson_arr_get(entry, i);
                    if (yyjson_is_str(item)) {
                        ps_session_console_push(session, yyjson_get_str(item));
                    }
                }
            } else if (yyjson_is_str(entry)) {
                ps_session_console_push(session, yyjson_get_str(entry));
            }
        } else if (strcmp(name, "notify_filelist_changed") == 0) {
            session->dirty |= PS_SESSION_DIRTY_FILES;
        } else if (strcmp(name, "notify_job_queue_changed") == 0) {
            session->dirty |= PS_SESSION_DIRTY_QUEUE;
        } else if (strcmp(name, "notify_history_changed") == 0) {
            session->dirty |= PS_SESSION_DIRTY_HISTORY;
        } else if (strcmp(name, "notify_klippy_ready") == 0) {
            session->status.klippy_ready = true;
            session->awaiting_pong = false;
            session->last_ping_ms = now;
            if (session->state == PS_SESSION_LIVE) {
                session->state = PS_SESSION_DISCOVERING;
                session->status.state = PS_SESSION_DISCOVERING;
                session->status.connected = true;
                session->discovery_deadline_ms = now + (int64_t)PS_SESSION_DISCOVERY_MS;
                session->pending = PS_SESSION_PENDING_NONE;
                error = ps_session_send_request(session, "printer.objects.list", NULL);
            }
        } else if (strcmp(name, "notify_klippy_disconnected") == 0 ||
                   strcmp(name, "notify_klippy_shutdown") == 0) {
            session->status.klippy_ready = false;
            session->status.stale = true;
        }
    }
    ps_json_release(&document);
    return error;
}

bool ps_session_update_staleness(ps_session *session, int64_t now) {
    bool stale = session->state == PS_SESSION_LIVE &&
                 (!session->status.klippy_ready || session->status.last_status_monotonic_ms == 0 ||
                  now - session->status.last_status_monotonic_ms > (int64_t)session->stale_ms);
    session->status.stale = stale;
    return stale;
}

bool ps_session_is_stale(const ps_session *session, int64_t now) {
    if (session == NULL || session->state != PS_SESSION_LIVE) {
        return false;
    }
    return !session->status.klippy_ready || session->status.last_status_monotonic_ms == 0 ||
           now - session->status.last_status_monotonic_ms > (int64_t)session->stale_ms;
}
