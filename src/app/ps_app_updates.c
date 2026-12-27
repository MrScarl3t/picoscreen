/*
 * Purpose: Fetches Moonraker update status and power devices without blocking.
 * Ownership: Owns its job and parsed state; borrows app response storage until close.
 * Threading: Single-threaded; called from the runtime poll loop only.
 * Lifetime: One request at a time; close() aborts and frees the fd.
 * Related: app/ps_app_updates.h, net/ps_updates_net.h, ui/screens/ps_system_updates.c.
 */
#include "app/ps_app_updates.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/ps_policy.h"
#include "core/ps_time.h"
#include "net/ps_updates_net.h"

#define PS_UPDATES_STATUS_PATH "/machine/update/status"
#define PS_UPDATES_POWER_PATH "/machine/device_power/devices"
#define PS_UPDATES_REFRESH_MS 60000
#define PS_UPDATES_RETRY_MS 5000

static bool updates_differ(const ps_update_status *a, const ps_update_status *b) {
    uint8_t index;
    if (a->enabled != b->enabled || a->count != b->count || a->available != b->available ||
        a->truncated != b->truncated || a->busy != b->busy) {
        return true;
    }
    for (index = 0; index < a->count && index < PS_UPDATE_COMPONENT_MAX; index++) {
        if (a->components[index].state != b->components[index].state ||
            a->components[index].detached != b->components[index].detached ||
            a->components[index].commits_behind != b->components[index].commits_behind ||
            strcmp(a->components[index].name, b->components[index].name) != 0 ||
            strcmp(a->components[index].current, b->components[index].current) != 0 ||
            strcmp(a->components[index].remote, b->components[index].remote) != 0) {
            return true;
        }
    }
    return false;
}

static bool power_differ(const ps_power_devices *a, const ps_power_devices *b) {
    uint8_t index;
    if (a->enabled != b->enabled || a->count != b->count || a->available != b->available ||
        a->truncated != b->truncated) {
        return true;
    }
    for (index = 0; index < a->count && index < PS_POWER_DEVICE_MAX; index++) {
        if (a->devices[index].on != b->devices[index].on ||
            a->devices[index].locked_while_printing != b->devices[index].locked_while_printing ||
            strcmp(a->devices[index].device, b->devices[index].device) != 0 ||
            strcmp(a->devices[index].status, b->devices[index].status) != 0) {
            return true;
        }
    }
    return false;
}

void ps_app_updates_init(ps_app_updates *updates, const ps_app_options *options, bool allow,
                         ps_http_response *response) {
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    if (updates == NULL || options == NULL || response == NULL) {
        return;
    }
    ps_http_async_reset(&updates->job);
    updates->response = response;
    updates->url.host[0] = '\0';
    updates->url.port = 0;
    updates->url.tls = false;
    updates->token[0] = '\0';
    ps_updates_init(&updates->updates);
    ps_power_devices_init(&updates->power);
    updates->next_ms = 0;
    updates->stage = 0;
    updates->busy = false;
    updates->refreshing = false;
    updates->enabled = false;
    updates->power_unavailable = false;
    updates->check_enabled = allow;
    updates->check_requested = false;
    updates->check = NULL;
    updates->check_status = PS_ERR_STALE;
    updates->check_generation = 0;
    updates->checked_ms = 0;
    memset(&updates->check_release, 0, sizeof(updates->check_release));
    if (!allow || options->url[0] == '\0' || ps_url_parse(options->url, &updates->url) != PS_OK ||
        !ps_url_supported_host(updates->url.host)) {
        return;
    }
    if (token != NULL) {
        snprintf(updates->token, sizeof(updates->token), "%s", token);
    }
    updates->enabled = true;
}

int ps_app_updates_fd(const ps_app_updates *updates) {
    return ps_http_async_active(&updates->job) ? updates->job.fd : -1;
}

short ps_app_updates_events(const ps_app_updates *updates) {
    return ps_http_async_events(&updates->job);
}

int64_t ps_app_updates_deadline(const ps_app_updates *updates) {
    int64_t http = ps_http_async_deadline(&updates->job);
    int64_t check = ps_app_self_update_deadline(updates->check);
    return check > 0 && (http <= 0 || check < http) ? check : http;
}

static void start_stage(ps_app_updates *updates, int64_t now) {
    const char *path = updates->stage == 0 ? PS_UPDATES_STATUS_PATH : PS_UPDATES_POWER_PATH;
    ps_http_timeouts timeouts;
    ps_http_timeouts_default(&timeouts);
    updates->busy = true;
    if (ps_http_async_begin(&updates->job, &updates->url, path, updates->token, &timeouts) !=
        PS_OK) {
        updates->busy = false;
        updates->refreshing = false;
        updates->next_ms = now + PS_UPDATES_RETRY_MS;
    }
}

bool ps_app_updates_step(ps_app_updates *updates, bool live, bool refresh_rpc_pending, int64_t now,
                         ps_update_status *out_updates, ps_power_devices *out_power) {
    bool changed = false;
    if (updates == NULL || out_updates == NULL || out_power == NULL) {
        return false;
    }
    if (!live) {
        if (ps_http_async_active(&updates->job)) {
            ps_http_async_abort(&updates->job);
        }
        updates->busy = false;
        updates->refreshing = false;
        updates->next_ms = 0;
        updates->power_unavailable = false;
        return false;
    }
    if (!refresh_rpc_pending && ps_updates_take_refresh_request() && updates->enabled &&
        ps_policy_allow_updates_ui()) {
        if (ps_http_async_active(&updates->job)) {
            ps_http_async_abort(&updates->job);
        }
        updates->busy = false;
        updates->stage = 0;
        updates->next_ms = 0;
        updates->refreshing = true;
    }
    if (!updates->enabled || !ps_policy_allow_updates_ui()) {
        if (ps_http_async_active(&updates->job)) {
            ps_http_async_abort(&updates->job);
        }
        updates->busy = false;
        updates->refreshing = false;
        return false;
    }
    if (ps_http_async_active(&updates->job)) {
        ps_err_t error;
        if (!ps_http_async_step(&updates->job, updates->response)) {
            return false;
        }
        error = ps_http_async_error(&updates->job);
        if (updates->stage == 0)
            updates->refreshing = false;
        if (error == PS_OK && updates->stage == 0) {
            ps_update_status parsed;
            ps_updates_init(&parsed);
            if (ps_parse_update_status(updates->response->body, updates->response->body_length,
                                       &parsed) == PS_OK) {
                changed = updates_differ(&parsed, out_updates);
                if (changed) {
                    updates->updates = parsed;
                    *out_updates = parsed;
                }
            }
        }
        if (updates->stage == 0 &&
            (error == PS_OK || error == PS_ERR_UNSUPPORTED || error == PS_ERR_HTTP)) {
            if (!updates->power_unavailable) {
                ps_http_async_abort(&updates->job);
                updates->stage = 1;
                start_stage(updates, now);
                return changed;
            }
            updates->next_ms = now + PS_UPDATES_REFRESH_MS;
        } else if (error == PS_OK) {
            ps_power_devices parsed;
            ps_err_t parse_err;
            ps_power_devices_init(&parsed);
            parse_err = ps_parse_power_devices(updates->response->body,
                                               updates->response->body_length, &parsed);
            if (parse_err == PS_OK) {
                changed = power_differ(&parsed, out_power);
                if (changed) {
                    updates->power = parsed;
                    *out_power = parsed;
                }
            } else if (parse_err == PS_ERR_UNSUPPORTED) {
                updates->power_unavailable = true;
            }
            updates->next_ms = now + PS_UPDATES_REFRESH_MS;
        } else if (error == PS_ERR_UNSUPPORTED || error == PS_ERR_HTTP) {
            int status = updates->response->status;
            if (error == PS_ERR_UNSUPPORTED || status == 400 || status == 404 || status == 405 ||
                status == 501) {
                updates->power_unavailable = true;
            }
            updates->next_ms = now + PS_UPDATES_REFRESH_MS;
        } else {
            updates->next_ms = now + PS_UPDATES_RETRY_MS;
        }
        ps_http_async_abort(&updates->job);
        updates->busy = false;
        updates->stage = 0;
        return changed;
    }
    if (refresh_rpc_pending || updates->busy || now < updates->next_ms) {
        return false;
    }
    updates->stage = 0;
    start_stage(updates, now);
    return false;
}

bool ps_app_updates_refreshing(const ps_app_updates *updates) {
    return updates != NULL && updates->refreshing;
}

void ps_app_updates_close(ps_app_updates *updates) {
    if (updates != NULL) {
        ps_http_async_abort(&updates->job);
        updates->busy = false;
        updates->refreshing = false;
        ps_app_self_update_cancel(&updates->check);
    }
}
