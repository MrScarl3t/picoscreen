/*
 * Purpose: Fetches Spoolman spool and lane status without blocking the loop.
 * Ownership: Owns the async job, response buffer, and parsed spool model.
 * Threading: Single-threaded; called from the runtime poll loop only.
 * Lifetime: One request at a time; close() aborts and frees the fd.
 * Related: app/ps_app_spools.h, net/ps_spools_net.h, ui/ps_spools.c.
 */
#include "app/ps_app_spools.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ps_time.h"
#include "net/ps_spools_net.h"

#define PS_SPOOLS_STATUS_PATH "/server/spoolman/status"
#define PS_SPOOLS_REFRESH_MS 15000
#define PS_SPOOLS_RETRY_MS 5000

static bool same_spools(const ps_spools *a, const ps_spools *b) {
    uint8_t index;
    if (a->enabled != b->enabled || a->available != b->available || a->active_id != b->active_id ||
        a->truncated != b->truncated || a->spool_count != b->spool_count ||
        a->lane_count != b->lane_count) {
        return false;
    }
    for (index = 0; index < a->spool_count && index < PS_SPOOL_MAX; index++) {
        if (a->spools[index].id != b->spools[index].id ||
            a->spools[index].remaining_pct != b->spools[index].remaining_pct ||
            a->spools[index].remaining_g != b->spools[index].remaining_g ||
            a->spools[index].color_rgb != b->spools[index].color_rgb ||
            a->spools[index].active != b->spools[index].active ||
            strcmp(a->spools[index].name, b->spools[index].name) != 0 ||
            strcmp(a->spools[index].material, b->spools[index].material) != 0) {
            return false;
        }
    }
    for (index = 0; index < a->lane_count && index < PS_TOOL_LANE_MAX; index++) {
        if (a->lanes[index].present != b->lanes[index].present ||
            a->lanes[index].index != b->lanes[index].index ||
            a->lanes[index].spool_id != b->lanes[index].spool_id ||
            a->lanes[index].remaining_pct != b->lanes[index].remaining_pct ||
            a->lanes[index].color_rgb != b->lanes[index].color_rgb ||
            strcmp(a->lanes[index].material, b->lanes[index].material) != 0) {
            return false;
        }
    }
    return true;
}

void ps_app_spools_init(ps_app_spools *spools, const ps_app_options *options, bool allow) {
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    if (spools == NULL || options == NULL) {
        return;
    }
    memset(spools, 0, sizeof(*spools));
    ps_spools_init(&spools->spools);
    spools->job.fd = -1;
    if (!allow || options->url[0] == '\0' || ps_url_parse(options->url, &spools->url) != PS_OK ||
        !ps_url_supported_host(spools->url.host)) {
        return;
    }
    if (token != NULL) {
        snprintf(spools->token, sizeof(spools->token), "%s", token);
    }
    spools->enabled = true;
}

int ps_app_spools_fd(const ps_app_spools *spools) {
    return ps_http_async_active(&spools->job) ? spools->job.fd : -1;
}

short ps_app_spools_events(const ps_app_spools *spools) {
    return ps_http_async_events(&spools->job);
}

int64_t ps_app_spools_deadline(const ps_app_spools *spools) {
    return ps_http_async_deadline(&spools->job);
}

bool ps_app_spools_step(ps_app_spools *spools, bool live, int64_t now, ps_spools *out_spools) {
    if (spools == NULL || out_spools == NULL || !spools->enabled) {
        return false;
    }
    if (ps_http_async_active(&spools->job)) {
        ps_err_t error;
        if (!ps_http_async_step(&spools->job, &spools->response)) {
            return false;
        }
        error = ps_http_async_error(&spools->job);
        if (error == PS_OK) {
            ps_spools parsed;
            ps_spools_init(&parsed);
            if (ps_parse_spoolman_status(spools->response.body, spools->response.body_length,
                                         &parsed) == PS_OK) {
                bool changed = !same_spools(&parsed, out_spools);
                spools->spools = parsed;
                *out_spools = parsed;
                ps_http_async_abort(&spools->job);
                spools->busy = false;
                spools->next_ms = now + PS_SPOOLS_REFRESH_MS;
                return changed;
            }
        } else if (error == PS_ERR_UNSUPPORTED || error == PS_ERR_AUTH) {
            spools->enabled = false;
        }
        ps_http_async_abort(&spools->job);
        spools->busy = false;
        spools->next_ms = now + PS_SPOOLS_RETRY_MS;
        return false;
    }
    if (!live || spools->busy || now < spools->next_ms) {
        return false;
    }
    {
        ps_http_timeouts timeouts;
        ps_http_timeouts_default(&timeouts);
        spools->busy = true;
        if (ps_http_async_begin(&spools->job, &spools->url, PS_SPOOLS_STATUS_PATH, spools->token,
                                &timeouts) != PS_OK) {
            spools->busy = false;
            spools->next_ms = now + PS_SPOOLS_RETRY_MS;
        }
    }
    return false;
}

void ps_app_spools_close(ps_app_spools *spools) {
    if (spools != NULL) {
        ps_http_async_abort(&spools->job);
    }
}
