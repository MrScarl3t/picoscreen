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
#include "core/ps_intent.h"
#include "core/ps_snapshot.h"
#include "core/ps_types.h"
#include "net/ps_cmd.h"
#include "net/ps_http.h"
#include "net/ps_json.h"
#include "net/ps_session_merge.h"
#include "net/ps_url.h"
#include "net/ps_ws.h"

#define PS_SESSION_TX_BYTES PS_WS_MAX_SEND
#define PS_SESSION_BACKOFF_MIN_MS 500u
#define PS_SESSION_BACKOFF_MAX_MS 10000u
#define PS_SESSION_DISCOVERY_MS 5000u
#define PS_SESSION_PING_MS 10000u
#define PS_SESSION_PONG_MS 5000u
#define PS_CMD_TIMEOUT_MS 5000u
#define PS_CMD_QUEUE_MAX 2u

#define PS_SESSION_DIRTY_FILES 1u
#define PS_SESSION_DIRTY_QUEUE 2u
#define PS_SESSION_DIRTY_HISTORY 4u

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

typedef enum ps_cmd_state {
    PS_CMD_IDLE = 0,
    PS_CMD_INFLIGHT = 1,
    PS_CMD_UNCERTAIN = 2
} ps_cmd_state;

/* The session owner receives completions for nonzero tags on accepted commands. */
typedef void (*ps_session_command_completed_fn)(uint32_t tag, ps_err_t error);

typedef struct ps_session_queue_entry {
    ps_command_intent intent;
} ps_session_queue_entry;

typedef struct ps_session_status {
    ps_session_state state;
    bool connected;
    bool stale;
    bool klippy_ready;
    uint32_t backoff_ms;
    uint32_t reconnect_count;
    uint32_t last_rtt_ms;
    uint32_t protocol_errors;
    int64_t last_message_monotonic_ms;
    int64_t last_status_monotonic_ms;
    double eventtime_s;
    uint64_t sequence;
    ps_cmd_state command_state;
    ps_err_t command_result;
    uint32_t accepted_commands;
    uint32_t rejected_commands;
    char error[64];
} ps_session_status;

/* Bounded console ring mirrored into ps_ui_model by ps_app_sync. */
#define PS_SESSION_CONSOLE_LINES 24
#define PS_SESSION_CONSOLE_WIDTH PS_CONSOLE_ENTRY_BYTES

typedef struct ps_session {
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_http_timeouts timeouts;
    ps_session_state state;
    ps_ws ws;
    ps_snapshot snapshot;
    ps_calibration calibration;
    ps_capabilities capabilities;
    ps_server_info server;
    ps_printer_id printer;
    ps_session_status status;
    char console[PS_SESSION_CONSOLE_LINES][PS_SESSION_CONSOLE_WIDTH];
    uint32_t console_head;
    uint32_t console_count;
    uint32_t console_seq;
    char kinematics[16];
    int64_t next_action_ms;
    int64_t discovery_deadline_ms;
    int64_t last_ping_ms;
    int64_t pong_deadline_ms;
    int64_t tx_deadline_ms;
    uint32_t backoff_ms;
    uint32_t next_id;
    uint32_t pending_id;
    ps_session_pending pending;
    ps_session_pending deferred;
    uint8_t pong_payload[PS_WS_MAX_CONTROL];
    size_t pong_length;
    bool pong_pending;
    bool awaiting_pong;
    bool started;
    bool auto_reconnect;
    uint32_t ping_interval_ms;
    uint32_t pong_timeout_ms;
    uint32_t stale_ms;
    uint64_t generation;
    bool control_enabled;
    uint32_t dirty;
    ps_cmd_state cmd_state;
    ps_intent_kind cmd_kind;
    uint32_t cmd_completion_tag;
    ps_session_command_completed_fn command_completed;
    uint32_t cmd_id;
    int64_t cmd_deadline_ms;
    ps_err_t cmd_result;
    ps_intent_gate gate;
    ps_session_queue_entry cmd_queue[PS_CMD_QUEUE_MAX];
    uint8_t cmd_queue_count;
    uint8_t arena[PS_JSON_ARENA_BYTES];
} ps_session;

void ps_session_init(ps_session *session);

/* Extracts "kinematics:" from a printer.cfg body and normalises common values. */
void ps_session_set_kinematics(ps_session *session, const char *cfg, size_t len);
/* Configures URL/token/timeouts; rejects TLS URLs (no WSS) with PS_ERR_UNSUPPORTED. */
ps_err_t ps_session_configure(ps_session *session, const char *url, const char *token,
                              const ps_http_timeouts *timeouts);
void ps_session_start(ps_session *session, int64_t now);
void ps_session_step(ps_session *session, int64_t now);
void ps_session_shutdown(ps_session *session);
/* Forces an immediate reconnect attempt and resets backoff. */
void ps_session_reconnect(ps_session *session, int64_t now);
/* When false, failures stay disconnected until a manual reconnect. */
void ps_session_set_auto_reconnect(ps_session *session, bool auto_reconnect);
/* Appends one bounded console line; oldest lines are overwritten after 24. */
void ps_session_console_push(ps_session *session, const char *line);
/* Seeds the console ring from a /server/gcode_store JSON body (oldest first). */
void ps_session_seed_gcode_store(ps_session *session, const char *json, size_t length);
const ps_session_status *ps_session_status_get(const ps_session *session);
const ps_snapshot *ps_session_snapshot_get(const ps_session *session);
bool ps_session_is_stale(const ps_session *session, int64_t now);
const char *ps_session_state_name(ps_session_state state);
const char *ps_cmd_state_name(ps_cmd_state state);

/* Control is opt-in; an unconfigured session rejects every mutating intent. */
void ps_session_set_control(ps_session *session, bool enabled);
bool ps_session_control_enabled(const ps_session *session);
uint64_t ps_session_generation_get(const ps_session *session);
uint32_t ps_session_take_dirty(ps_session *session);

/* Validates, encodes, and transmits at most once; never retries after a drop. */
ps_err_t ps_session_submit_intent(ps_session *session, const ps_command_intent *intent,
                                  int64_t now);
/* True when an intent of this kind is queued or awaiting its response. */
bool ps_session_intent_pending(const ps_session *session, ps_intent_kind kind);

#endif /* PS_SESSION_H */
