/*
 * Purpose: Tiny bounded HTTP control UI served by the device on the poll() loop.
 * Ownership: Owns one listening socket and two fixed client slots; caller owns the struct.
 * Threading: Single poll() loop only; never blocks, spawns threads, or allocates.
 * Lifetime: Opened in ps_app_run, stepped each tick, closed on shutdown; buffers are fixed.
 * Related: net/ps_remote_ui.c, net/ps_remote_ui_page.c, app/ps_app_loop.c, config/settings.def
 */
#ifndef PS_REMOTE_UI_H
#define PS_REMOTE_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_REMOTE_UI_CLIENTS 2
#define PS_REMOTE_UI_REQ_MAX 2048
#define PS_REMOTE_UI_OUT_MAX 12288
#define PS_REMOTE_UI_DEADLINE_MS 2000
#define PS_REMOTE_UI_NAME_MAX 128
#define PS_REMOTE_UI_STATE_MAX 16

/* Allowlisted remote commands; destructive ones confirm in the page before POST. */
typedef enum ps_remote_cmd {
    PS_REMOTE_CMD_NONE = 0,
    PS_REMOTE_CMD_PAUSE,
    PS_REMOTE_CMD_RESUME,
    PS_REMOTE_CMD_CANCEL,
    PS_REMOTE_CMD_LIGHT_ON,
    PS_REMOTE_CMD_LIGHT_OFF,
    PS_REMOTE_CMD_ESTOP
} ps_remote_cmd;

/* Snapshot copied by the app each tick; no pointers, no UI types. */
typedef struct ps_remote_ui_state {
    char state[PS_REMOTE_UI_STATE_MAX];
    char filename[PS_REMOTE_UI_NAME_MAX];
    float progress; /* 0..1, clamped by the server */
    uint32_t elapsed_s;
    uint32_t remaining_s;
    float nozzle_actual_c;
    float nozzle_target_c;
    float bed_actual_c;
    float bed_target_c;
    float host_temp_c;
    float mcu_temp_c;
    bool host_temp_valid;
    bool mcu_temp_valid;
    bool light_valid;
    bool light_on;
    int32_t link_state;
} ps_remote_ui_state;

typedef ps_err_t (*ps_remote_ui_cmd_fn)(ps_remote_cmd cmd, void *user_data);

typedef struct ps_remote_ui_client {
    int fd;
    int64_t deadline_ms;
    size_t req_len;
    size_t out_len;
    size_t out_sent;
    char req[PS_REMOTE_UI_REQ_MAX + 1];
    char out[PS_REMOTE_UI_OUT_MAX];
} ps_remote_ui_client;

typedef struct ps_remote_ui {
    int listen_fd;
    uint16_t port;
    ps_remote_ui_client clients[PS_REMOTE_UI_CLIENTS];
} ps_remote_ui;

/* Binds INADDR_ANY:port with SO_REUSEADDR and listen(4). port 0 disables the UI.
 * Returns 0 on success (including disabled) and -1 on bind/listen failure. */
int ps_remote_ui_init(ps_remote_ui *ui, uint16_t port);
/* Closes the listener and every client; safe to call twice. */
void ps_remote_ui_close(ps_remote_ui *ui);
/* Poll descriptor, or -1 when disabled. */
int ps_remote_ui_fd(const ps_remote_ui *ui);
/* poll() event mask for the descriptor, or 0 when disabled. */
short ps_remote_ui_events(const ps_remote_ui *ui);
/* Accepts, reads, replies, and closes without blocking. Call once per tick. */
void ps_remote_ui_step(ps_remote_ui *ui, const ps_remote_ui_state *state, ps_remote_ui_cmd_fn cmd,
                       void *user_data, int64_t now_ms);

/* Returns the self-contained HTML/JS page served at GET / and /index.html. */
const char *ps_remote_ui_page(void);

#endif /* PS_REMOTE_UI_H */
