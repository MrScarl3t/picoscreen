/*
 * Purpose: Drives the update-manager and power-device fetches over the poll loop.
 * Ownership: Owns one async HTTP job, its response, and parsed result models.
 * Threading: Single-threaded; all calls happen on the runtime thread.
 * Lifetime: Fixed-size fields; close() aborts any in-flight socket.
 * Related: net/ps_updates_net.h, core/ps_updates.h, ui/screens/ps_system_updates.c.
 */
#ifndef PS_APP_UPDATES_H
#define PS_APP_UPDATES_H

#include <stdbool.h>
#include <stdint.h>

#include "app/ps_app.h"
#include "core/ps_updates.h"
#include "net/ps_http.h"
#include "net/ps_http_async.h"
#include "net/ps_url.h"

typedef struct ps_app_updates {
    ps_http_async job;
    ps_http_response response;
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_update_status updates;
    ps_power_devices power;
    int64_t next_ms;
    uint8_t stage;
    bool busy;
    bool enabled;
} ps_app_updates;

/* Parses the Moonraker URL; `allow` false disables all fetching (bench). */
void ps_app_updates_init(ps_app_updates *updates, const ps_app_options *options, bool allow);
int ps_app_updates_fd(const ps_app_updates *updates);
short ps_app_updates_events(const ps_app_updates *updates);
int64_t ps_app_updates_deadline(const ps_app_updates *updates);
/* Advances status then power; true when either result changed. */
bool ps_app_updates_step(ps_app_updates *updates, bool live, int64_t now,
                         ps_update_status *out_updates, ps_power_devices *out_power);
void ps_app_updates_close(ps_app_updates *updates);

#endif /* PS_APP_UPDATES_H */
