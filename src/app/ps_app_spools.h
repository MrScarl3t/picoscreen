/*
 * Purpose: Drives Spoolman status and proxy spool-list fetches over the shared poll loop.
 * Ownership: Owns its job and parsed state; borrows app response storage until close.
 * Threading: Single-threaded; all calls happen on the runtime thread.
 * Lifetime: Fixed-size fields; close() aborts any in-flight socket.
 * Related: net/ps_spools_net.h, core/ps_spools.h, ui/ps_spools.c.
 */
#ifndef PS_APP_SPOOLS_H
#define PS_APP_SPOOLS_H

#include <stdbool.h>
#include <stdint.h>

#include "app/ps_app.h"
#include "core/ps_spools.h"
#include "net/ps_http.h"
#include "net/ps_http_async.h"
#include "net/ps_url.h"

typedef struct ps_app_spools {
    ps_http_async job;
    ps_http_response *response;
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_spools status;
    ps_spools spools;
    int64_t next_ms;
    uint8_t stage;
    bool busy;
    bool enabled;
    bool have_status;
} ps_app_spools;

/* Parses the Moonraker URL; `allow` false disables all fetching (bench). */
void ps_app_spools_init(ps_app_spools *spools, const ps_app_options *options, bool allow,
                        ps_http_response *response);
int ps_app_spools_fd(const ps_app_spools *spools);
short ps_app_spools_events(const ps_app_spools *spools);
int64_t ps_app_spools_deadline(const ps_app_spools *spools);
/* Advances the fetch; true when spool data changed. */
bool ps_app_spools_step(ps_app_spools *spools, bool live, int64_t now, ps_spools *out_spools);
void ps_app_spools_close(ps_app_spools *spools);

#endif /* PS_APP_SPOOLS_H */
