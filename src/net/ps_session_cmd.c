/*
 * Purpose: Owns the single in-flight mutating command, its timeout, and uncertainty.
 * Ownership: Mutates only the caller's ps_session; queues copy typed intents.
 * Threading: Single session owner thread; no locks or worker threads.
 * Lifetime: Queue entries copy intents; no retained pointers.
 * Related: net/ps_session.c, net/ps_cmd.c, core/ps_intent_validate.c.
 */
#include "net/ps_session_internal.h"

#include "net/ps_json_access.h"

#include <stdio.h>
#include <string.h>

typedef struct completion_batch {
    uint32_t tags[1u + PS_CMD_QUEUE_MAX];
    ps_err_t errors[1u + PS_CMD_QUEUE_MAX];
    uint8_t count;
} completion_batch;

static void set_cmd_state(ps_session *session, ps_cmd_state state) {
    session->cmd_state = state;
    session->status.command_state = state;
}

static void notify_completed(ps_session *session, uint32_t tag, ps_err_t error) {
    if (tag != 0 && session->command_completed)
        session->command_completed(tag, error);
}

static void batch_add(completion_batch *batch, uint32_t tag, ps_err_t error) {
    if (tag == 0 || batch->count >= (uint8_t)(1u + PS_CMD_QUEUE_MAX))
        return;
    batch->tags[batch->count] = tag;
    batch->errors[batch->count] = error;
    batch->count++;
}

static void batch_notify(ps_session *session, const completion_batch *batch) {
    for (uint8_t i = 0; i < batch->count; i++)
        notify_completed(session, batch->tags[i], batch->errors[i]);
}

static void complete_inflight(ps_session *session, ps_err_t error) {
    uint32_t tag = session->cmd_completion_tag;
    session->cmd_completion_tag = 0;
    notify_completed(session, tag, error);
}

static void clear_queue(ps_session *session) {
    completion_batch batch = {0};
    uint8_t count = session->cmd_queue_count;
    for (uint8_t i = 0; i < count; i++)
        batch_add(&batch, session->cmd_queue[i].intent.completion_tag, PS_ERR_IO);
    session->cmd_queue_count = 0;
    batch_notify(session, &batch);
}

static void mark_uncertain(ps_session *session) {
    completion_batch batch = {0};
    uint8_t count = session->cmd_queue_count;
    for (uint8_t i = 0; i < count; i++)
        batch_add(&batch, session->cmd_queue[i].intent.completion_tag, PS_ERR_IO);
    batch_add(&batch, session->cmd_completion_tag, PS_ERR_UNCERTAIN);
    session->cmd_id = 0;
    session->cmd_deadline_ms = 0;
    session->cmd_completion_tag = 0;
    session->cmd_queue_count = 0;
    session->cmd_result = PS_ERR_UNCERTAIN;
    session->status.command_result = PS_ERR_UNCERTAIN;
    set_cmd_state(session, PS_CMD_UNCERTAIN);
    batch_notify(session, &batch);
}

static ps_err_t queue_insert(ps_session *session, uint8_t index, const ps_command_intent *intent) {
    if (index > session->cmd_queue_count || session->cmd_queue_count >= PS_CMD_QUEUE_MAX) {
        return PS_ERR_BUSY;
    }
    if (index < session->cmd_queue_count) {
        memmove(&session->cmd_queue[index + 1], &session->cmd_queue[index],
                (size_t)(session->cmd_queue_count - index) * sizeof(session->cmd_queue[0]));
    }
    session->cmd_queue[index].intent = *intent;
    session->cmd_queue_count++;
    return PS_OK;
}

static ps_err_t validate_intent(const ps_session *session, const ps_command_intent *intent,
                                int64_t now, ps_intent_gate *gate_out) {
    ps_intent_context context;
    ps_intent_gate gate = session->gate;
    context.snapshot = &session->snapshot;
    context.caps = &session->capabilities;
    context.now_ms = now;
    context.firmware = session->server.firmware;
    if (!session->control_enabled) {
        context.session = PS_INTENT_READ_ONLY;
    } else if (session->state == PS_SESSION_LIVE && session->status.connected &&
               session->status.klippy_ready) {
        context.session = PS_INTENT_CONTROL;
    } else {
        context.session = PS_INTENT_OFFLINE;
    }
    gate.session_gen = session->generation;
    ps_err_t error = ps_intent_validate(intent, &context, &gate);
    if (error == PS_OK) {
        *gate_out = gate;
    }
    return error;
}

static ps_err_t send_now(ps_session *session, const ps_command_intent *intent, ps_cmd_method method,
                         const char *params, int64_t now) {
    uint32_t id = 0;
    ps_err_t error;
    session->cmd_completion_tag = intent->completion_tag;
    error = ps_session_send_request_id(session, ps_cmd_method_name(method), params, &id);
    if (error == PS_OK) {
        session->cmd_id = id;
        session->cmd_kind = intent->kind;
        session->cmd_deadline_ms = now + (int64_t)PS_CMD_TIMEOUT_MS;
        session->cmd_result = PS_OK;
        session->status.command_result = PS_OK;
        set_cmd_state(session, PS_CMD_INFLIGHT);
        return PS_OK;
    }
    if (error == PS_ERR_INCOMPLETE) {
        session->cmd_completion_tag = 0;
        error = queue_insert(session, 0, intent);
        if (error != PS_OK) {
            session->status.command_result = error;
            notify_completed(session, intent->completion_tag, error);
        }
        return error;
    }
    if (error == PS_ERR_INVALID || error == PS_ERR_TOO_LARGE || error == PS_ERR_BUSY) {
        session->cmd_completion_tag = 0;
        session->status.command_result = error;
        notify_completed(session, intent->completion_tag, error);
        return error;
    }
    mark_uncertain(session);
    return PS_ERR_UNCERTAIN;
}

void ps_session_set_control(ps_session *session, bool enabled) {
    if (session != NULL) {
        session->control_enabled = enabled;
    }
}

bool ps_session_control_enabled(const ps_session *session) {
    return session != NULL && session->control_enabled;
}

uint64_t ps_session_generation_get(const ps_session *session) {
    return session == NULL ? 0 : session->generation;
}

uint32_t ps_session_take_dirty(ps_session *session) {
    uint32_t dirty;
    if (session == NULL) {
        return 0;
    }
    dirty = session->dirty;
    session->dirty = 0;
    return dirty;
}

bool ps_session_intent_pending(const ps_session *session, ps_intent_kind kind) {
    if (session == NULL)
        return false;
    if (session->cmd_state == PS_CMD_INFLIGHT && session->cmd_kind == kind)
        return true;
    for (uint8_t i = 0; i < session->cmd_queue_count; i++) {
        if (session->cmd_queue[i].intent.kind == kind)
            return true;
    }
    return false;
}

ps_err_t ps_session_submit_intent(ps_session *session, const ps_command_intent *intent,
                                  int64_t now) {
    ps_intent_gate gate;
    ps_cmd_method method = PS_CMD_GCODE_SCRIPT;
    char params[PS_CMD_PARAMS_MAX];
    size_t length = 0;
    ps_err_t error;
    if (session == NULL || intent == NULL) {
        return PS_ERR_INVALID;
    }
    if (session->cmd_state == PS_CMD_UNCERTAIN) {
        session->status.rejected_commands++;
        session->status.command_result = PS_ERR_UNCERTAIN;
        return PS_ERR_UNCERTAIN;
    }
    error = validate_intent(session, intent, now, &gate);
    if (error == PS_OK) {
        error =
            ps_cmd_encode(intent, &session->capabilities, &method, params, sizeof(params), &length);
    }
    if (error != PS_OK) {
        session->status.rejected_commands++;
        session->status.command_result = error;
        return error;
    }
    if (session->cmd_state == PS_CMD_INFLIGHT || session->cmd_queue_count > 0) {
        error = queue_insert(session, session->cmd_queue_count, intent);
        if (error != PS_OK) {
            session->status.rejected_commands++;
            session->status.command_result = error;
        } else {
            session->gate = gate;
            session->status.accepted_commands++;
        }
        return error;
    }
    error = send_now(session, intent, method, params, now);
    if (error == PS_OK) {
        session->gate = gate;
        session->status.accepted_commands++;
    } else {
        session->status.rejected_commands++;
    }
    return error;
}

void ps_session_cmd_step(ps_session *session, int64_t now) {
    ps_session_queue_entry entry;
    ps_intent_gate gate;
    ps_cmd_method method = PS_CMD_GCODE_SCRIPT;
    char params[PS_CMD_PARAMS_MAX];
    size_t length = 0;
    ps_err_t error;
    if (session == NULL) {
        return;
    }
    if (session->cmd_state == PS_CMD_INFLIGHT) {
        if (now >= session->cmd_deadline_ms) {
            mark_uncertain(session);
        }
        return;
    }
    if (session->cmd_state == PS_CMD_UNCERTAIN) {
        if (session->cmd_queue_count > 0) {
            clear_queue(session);
        }
        return;
    }
    if (session->cmd_queue_count == 0) {
        return;
    }
    if (session->state != PS_SESSION_LIVE || !ps_ws_is_open(&session->ws)) {
        clear_queue(session);
        return;
    }
    entry = session->cmd_queue[0];
    session->cmd_queue_count--;
    if (session->cmd_queue_count > 0) {
        memmove(&session->cmd_queue[0], &session->cmd_queue[1],
                (size_t)session->cmd_queue_count * sizeof(session->cmd_queue[0]));
    }
    error = validate_intent(session, &entry.intent, now, &gate);
    if (error == PS_OK) {
        error = ps_cmd_encode(&entry.intent, &session->capabilities, &method, params,
                              sizeof(params), &length);
    }
    if (error != PS_OK) {
        session->status.command_result = error;
        set_cmd_state(session, PS_CMD_IDLE);
        notify_completed(session, entry.intent.completion_tag, error);
        return;
    }
    error = send_now(session, &entry.intent, method, params, now);
    if (error == PS_OK)
        session->gate = gate;
}

void ps_session_cmd_fail(ps_session *session) {
    if (session == NULL) {
        return;
    }
    if (session->cmd_state == PS_CMD_INFLIGHT) {
        mark_uncertain(session);
        return;
    }
    clear_queue(session);
}

bool ps_session_cmd_handle_result(ps_session *session, uint32_t id, yyjson_val *root) {
    if (session == NULL || session->cmd_state != PS_CMD_INFLIGHT || id != session->cmd_id) {
        return false;
    }
    session->cmd_result = (jsonrpc_envelope_ok(root) && yyjson_obj_get(root, "result") != NULL)
                              ? PS_OK
                              : PS_ERR_PROTOCOL;
    session->status.command_result = session->cmd_result;
    session->cmd_id = 0;
    session->cmd_deadline_ms = 0;
    set_cmd_state(session, PS_CMD_IDLE);
    complete_inflight(session, session->cmd_result);
    return true;
}
