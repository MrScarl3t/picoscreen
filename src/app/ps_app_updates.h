/*
 * Purpose: Drives the update-manager and power-device fetches over the poll loop.
 * Ownership: Owns its job and parsed state; borrows app response storage until close.
 * Threading: Single-threaded; all calls happen on the runtime thread.
 * Lifetime: Fixed-size fields; close() aborts any in-flight socket.
 * Related: net/ps_updates_net.h, core/ps_updates.h, ui/screens/ps_system_updates.c.
 */
#ifndef PS_APP_UPDATES_H
#define PS_APP_UPDATES_H

#include <stdbool.h>
#include <stdint.h>

#include "app/ps_app.h"
#include "app/ps_app_self_update.h"
#include "app/ps_app_self_update_install.h"
#include "core/ps_updates.h"
#include "net/ps_http.h"
#include "net/ps_http_async.h"
#include "net/ps_url.h"
#include "ui/ps_ui_types.h"

typedef struct ps_app_updates {
    ps_http_async job;
    ps_http_response *response;
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_update_status updates;
    ps_power_devices power;
    int64_t next_ms;
    uint8_t stage;
    bool busy;
    bool refreshing;
    bool enabled;
    bool power_unavailable;
    bool check_enabled;
    bool check_requested;
    ps_app_self_update_check *check;
    ps_update_channel check_channel;
    char check_url[PS_SETTING_STRING_MAX];
    ps_err_t check_status;
    ps_app_self_update_release check_release;
    uint64_t check_generation;
    int64_t checked_ms;
} ps_app_updates;

/* Parses the Moonraker URL; `allow` false disables all fetching (bench). */
void ps_app_updates_init(ps_app_updates *updates, const ps_app_options *options, bool allow,
                         ps_http_response *response);
int ps_app_updates_fd(const ps_app_updates *updates);
short ps_app_updates_events(const ps_app_updates *updates);
int64_t ps_app_updates_deadline(const ps_app_updates *updates);
/* Advances status then power; true when either result changed. */
bool ps_app_updates_step(ps_app_updates *updates, bool live, bool refresh_rpc_pending, int64_t now,
                         ps_update_status *out_updates, ps_power_devices *out_power);
/* True while fetching status in response to an explicit refresh request. */
bool ps_app_updates_refreshing(const ps_app_updates *updates);
void ps_app_updates_close(ps_app_updates *updates);

/* The check is read-only and can run without a Moonraker session. */
ps_err_t ps_app_updates_request_check(ps_app_updates *updates, const ps_settings *settings,
                                      const char *isa, const char *tier, int64_t now);
/* Advance the downloader. True when a result changes or gets invalidated. */
bool ps_app_updates_check_step(ps_app_updates *updates, const ps_settings *settings, int64_t now);
/* Copies a release only on PS_OK. INCOMPLETE means running; STALE means no current result. */
ps_err_t ps_app_updates_check_status(const ps_app_updates *updates,
                                     ps_app_self_update_release *release);
void ps_app_updates_copy_check_model(const ps_app_updates *updates, ps_ui_model *model);
/* Rebuild from current runtime settings before preparing and confirming a request. */
ps_err_t ps_app_updates_install_offer(const ps_app_updates *updates, const ps_app_options *options,
                                      ps_app_update_offer *out);

#endif /* PS_APP_UPDATES_H */
