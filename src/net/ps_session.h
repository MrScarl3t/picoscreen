/*
 * Purpose: Declares the single-owner Moonraker WebSocket session state machine.
 * Ownership: Caller owns the ps_session; it owns its socket, snapshot, and buffers.
 * Threading: One session is driven by one thread through ps_session_step.
 * Lifetime: Snapshots are copied values valid until the next update; no heap.
 * Related: net/ps_ws.h, core/ps_snapshot.h, ui/ps_subjects.h.
 */
#ifndef PS_SESSION_H
#define PS_SESSION_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "core/ps_snapshot.h"
#include "core/ps_types.h"
#include "net/ps_http.h"
#include "net/ps_json.h"
#include "net/ps_url.h"
#include "net/ps_ws.h"

#define PS_SESSION_TX_BYTES 8192u
#define PS_SESSION_BACKOFF_MIN_MS 500u
#define PS_SESSION_BACKOFF_MAX_MS 10000u
#define PS_SESSION_DISCOVERY_MS 5000u
#define PS_SESSION_PING_MS 10000u
#define PS_SESSION_PONG_MS 5000u

typedef enum ps_session_state {
    PS_SESSION_DISCONNECTED = 0,
    PS_SESSION_CONNECTING = 1,
    PS_SESSION_DISCOVERING = 2,
    PS_SESSION_SUBSCRIBING = 3,
    PS_SESSION_LIVE = 4,
    PS_SESSION_BACKOFF = 5
} ps_session_state;

typedef enum ps_session_pending {
    PS_SESSION_PENDING_NONE = 0,
    PS_SESSION_PENDING_SERVER = 1,
    PS_SESSION_PENDING_PRINTER = 2,
    PS_SESSION_PENDING_OBJECTS = 3,
    PS_SESSION_PENDING_SUBSCRIBE = 4
} ps_session_pending;

typedef struct ps_session_status {
    ps_session_state state;
    bool connected;
    bool stale;
    bool klippy_ready;
    uint32_t backoff_ms;
    uint32_t reconnect_count;
    uint32_t protocol_errors;
    int64_t last_message_monotonic_ms;
    int64_t last_status_monotonic_ms;
    double eventtime_s;
    uint64_t sequence;
    char error[64];
} ps_session_status;

typedef struct ps_session {
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_http_timeouts timeouts;
    ps_session_state state;
    ps_ws ws;
    ps_snapshot snapshot;
    ps_capabilities capabilities;
    ps_server_info server;
    ps_printer_id printer;
    ps_session_status status;
    int64_t next_action_ms;
    int64_t discovery_deadline_ms;
    int64_t last_ping_ms;
    int64_t pong_deadline_ms;
    uint32_t backoff_ms;
    uint32_t next_id;
    uint32_t pending_id;
    ps_session_pending pending;
    bool awaiting_pong;
    bool started;
    uint32_t ping_interval_ms;
    uint32_t pong_timeout_ms;
    uint32_t stale_ms;
    uint8_t arena[PS_JSON_ARENA_BYTES];
    char tx[PS_SESSION_TX_BYTES];
} ps_session;

void ps_session_init(ps_session *session);
ps_err_t ps_session_configure(ps_session *session, const char *url, const char *token,
                              const ps_http_timeouts *timeouts);
void ps_session_start(ps_session *session, int64_t now);
void ps_session_step(ps_session *session, int64_t now);
void ps_session_shutdown(ps_session *session);
const ps_session_status *ps_session_status_get(const ps_session *session);
const ps_snapshot *ps_session_snapshot_get(const ps_session *session);
bool ps_session_is_stale(const ps_session *session, int64_t now);
const char *ps_session_state_name(ps_session_state state);

#endif /* PS_SESSION_H */
