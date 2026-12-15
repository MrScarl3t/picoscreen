/*
 * Purpose: Shares request, discovery, merge, and failure helpers inside src/net.
 * Ownership: Internal to ps_session.c and ps_session_parse.c.
 * Threading: Called only by the session owner thread.
 * Lifetime: All buffers are owned by the ps_session value.
 * Related: net/ps_session.h, net/ps_session.c, net/ps_session_parse.c.
 */
#ifndef PS_SESSION_INTERNAL_H
#define PS_SESSION_INTERNAL_H

#include "net/ps_session.h"
#include "net/ps_session_merge.h"

#include "yyjson.h"

ps_err_t ps_session_send_request(ps_session *session, const char *method, const char *params);
ps_err_t ps_session_send_request_id(ps_session *session, const char *method, const char *params,
                                    uint32_t *id_out);
ps_err_t ps_session_send_subscribe(ps_session *session);
ps_err_t ps_session_handle_text(ps_session *session, const uint8_t *data, size_t length,
                                int64_t now);
ps_err_t ps_session_fail(ps_session *session, ps_err_t cause, const char *message, int64_t now);
void ps_session_merge_status(ps_session *session, yyjson_val *status, int64_t now);
bool ps_session_update_staleness(ps_session *session, int64_t now);
void ps_session_cmd_step(ps_session *session, int64_t now);
void ps_session_cmd_fail(ps_session *session);
bool ps_session_cmd_handle_result(ps_session *session, uint32_t id, yyjson_val *root);
/* Exposes the session calibration sidecar for raw printer.cfg parsing. */
ps_calibration *ps_session_calibration_edit(ps_session *session);

#endif /* PS_SESSION_INTERNAL_H */
