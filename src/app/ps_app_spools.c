/*
 * Purpose: Fetches Spoolman status then the real spool list via the proxy without blocking.
 * Ownership: Owns its job and parsed state; borrows app response storage until close.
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
#define PS_SPOOLS_PROXY_PATH "/server/spoolman/proxy"
#define PS_SPOOLS_PROXY_BODY "{\"request_method\":\"GET\",\"path\":\"/v1/spool\"}"
#define PS_SPOOLS_REFRESH_MS 15000
#define PS_SPOOLS_RETRY_MS 5000
#define PS_SPOOLS_STAGE_STATUS 0
#define PS_SPOOLS_STAGE_LIST 1

static bool same_spools(const ps_spools *a, const ps_spools *b) {
    uint8_t index;
    if (a->enabled != b->enabled || a->available != b->available || a->active_id != b->active_id ||
        a->truncated != b->truncated || a->spool_count != b->spool_count ||
        a->lane_count != b->lane_count)
        return false;
    for (index = 0; index < a->spool_count && index < PS_SPOOL_MAX; index++) {
        const ps_spool *x = &a->spools[index];
        const ps_spool *y = &b->spools[index];
        if (x->id != y->id || x->remaining_pct != y->remaining_pct ||
            x->remaining_g != y->remaining_g || x->color_rgb != y->color_rgb ||
            x->active != y->active || strcmp(x->name, y->name) != 0 ||
            strcmp(x->material, y->material) != 0)
            return false;
    }
    for (index = 0; index < a->lane_count && index < PS_TOOL_LANE_MAX; index++) {
        const ps_tool_lane *x = &a->lanes[index];
        const ps_tool_lane *y = &b->lanes[index];
        if (x->present != y->present || x->index != y->index || x->spool_id != y->spool_id ||
            x->remaining_pct != y->remaining_pct || x->color_rgb != y->color_rgb ||
            strcmp(x->material, y->material) != 0)
            return false;
    }
    return true;
}

static bool publish(ps_app_spools *app, const ps_spools *next, ps_spools *out) {
    bool changed = !same_spools(next, out);
    app->spools = *next;
    *out = *next;
    return changed;
}

static void combine(ps_spools *out, const ps_spools *status, const ps_spools *list) {
    uint8_t index;
    const ps_spools *base = (list->spool_count > 0 || status->spool_count == 0) ? list : status;
    *out = *base;
    out->enabled = status->enabled;
    out->available = status->available;
    out->truncated = status->truncated || base->truncated;
    out->lane_count = status->lane_count;
    memcpy(out->lanes, status->lanes, sizeof(out->lanes));
    out->active_id = status->active_id != 0 ? status->active_id : base->active_id;
    for (index = 0; index < out->spool_count; index++)
        out->spools[index].active = out->active_id != 0 && out->spools[index].id == out->active_id;
}

void ps_app_spools_init(ps_app_spools *spools, const ps_app_options *options, bool allow,
                        ps_http_response *response) {
    const char *token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    if (spools == NULL || options == NULL || response == NULL)
        return;
    ps_http_async_reset(&spools->job);
    spools->response = response;
    spools->url.host[0] = '\0';
    spools->url.port = 0;
    spools->url.tls = false;
    spools->token[0] = '\0';
    ps_spools_init(&spools->status);
    ps_spools_init(&spools->spools);
    spools->next_ms = 0;
    spools->stage = 0;
    spools->busy = false;
    spools->enabled = false;
    spools->have_status = false;
    if (!allow || options->url[0] == '\0' || ps_url_parse(options->url, &spools->url) != PS_OK ||
        !ps_url_supported_host(spools->url.host))
        return;
    if (token != NULL)
        snprintf(spools->token, sizeof(spools->token), "%s", token);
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

static void start_status(ps_app_spools *spools, int64_t now) {
    ps_http_timeouts timeouts;
    ps_http_timeouts_default(&timeouts);
    spools->busy = true;
    spools->stage = PS_SPOOLS_STAGE_STATUS;
    if (ps_http_async_begin(&spools->job, &spools->url, PS_SPOOLS_STATUS_PATH, spools->token,
                            &timeouts) != PS_OK) {
        spools->busy = false;
        spools->next_ms = now + PS_SPOOLS_RETRY_MS;
    }
}

static bool start_list(ps_app_spools *spools, int64_t now) {
    ps_http_timeouts timeouts;
    ps_http_timeouts_default(&timeouts);
    spools->stage = PS_SPOOLS_STAGE_LIST;
    if (ps_http_async_begin_post(&spools->job, &spools->url, PS_SPOOLS_PROXY_PATH,
                                 "application/json", PS_SPOOLS_PROXY_BODY,
                                 strlen(PS_SPOOLS_PROXY_BODY), spools->token, &timeouts) == PS_OK)
        return true;
    spools->busy = false;
    spools->next_ms = now + PS_SPOOLS_RETRY_MS;
    return false;
}

static bool publish_disabled(ps_app_spools *spools, ps_spools *out) {
    ps_spools cleared;
    ps_spools_init(&cleared);
    spools->enabled = false;
    spools->have_status = false;
    ps_spools_init(&spools->status);
    ps_spools_init(&spools->spools);
    return publish(spools, &cleared, out);
}

bool ps_app_spools_step(ps_app_spools *spools, bool live, int64_t now, ps_spools *out_spools) {
    if (spools == NULL || out_spools == NULL || !spools->enabled)
        return false;
    if (ps_http_async_active(&spools->job)) {
        ps_err_t error;
        if (!ps_http_async_step(&spools->job, spools->response))
            return false;
        error = ps_http_async_error(&spools->job);
        if (spools->stage == PS_SPOOLS_STAGE_STATUS) {
            if (error == PS_OK) {
                ps_spools parsed;
                ps_err_t parsed_error;
                ps_spools_init(&parsed);
                parsed_error = ps_parse_spoolman_status(spools->response->body,
                                                        spools->response->body_length, &parsed);
                if (parsed_error == PS_OK) {
                    spools->status = parsed;
                    spools->have_status = true;
                    ps_http_async_abort(&spools->job);
                    if (start_list(spools, now))
                        return false;
                    {
                        ps_spools combined;
                        combine(&combined, &spools->status, &spools->spools);
                        return publish(spools, &combined, out_spools);
                    }
                }
                if (parsed_error == PS_ERR_UNSUPPORTED) {
                    ps_spools combined;
                    spools->status = parsed;
                    spools->have_status = false;
                    ps_http_async_abort(&spools->job);
                    spools->busy = false;
                    spools->next_ms = now + PS_SPOOLS_RETRY_MS;
                    combine(&combined, &parsed, &parsed);
                    return publish(spools, &combined, out_spools);
                }
                ps_http_async_abort(&spools->job);
                spools->busy = false;
                spools->next_ms = now + PS_SPOOLS_RETRY_MS;
                return false;
            }
            if (error == PS_ERR_UNSUPPORTED || error == PS_ERR_AUTH ||
                (error == PS_ERR_HTTP && spools->response->status == 404)) {
                ps_http_async_abort(&spools->job);
                spools->busy = false;
                return publish_disabled(spools, out_spools);
            }
            ps_http_async_abort(&spools->job);
            spools->busy = false;
            spools->next_ms = now + PS_SPOOLS_RETRY_MS;
            return false;
        }
        if (error == PS_OK) {
            ps_spools list;
            ps_err_t parsed_error;
            ps_spools_init(&list);
            parsed_error = ps_parse_spoolman_spools(spools->response->body,
                                                    spools->response->body_length, &list);
            ps_http_async_abort(&spools->job);
            spools->busy = false;
            if (parsed_error == PS_OK) {
                ps_spools combined;
                combine(&combined, &spools->status, &list);
                spools->next_ms = now + PS_SPOOLS_REFRESH_MS;
                return publish(spools, &combined, out_spools);
            }
            spools->next_ms = now + PS_SPOOLS_RETRY_MS;
            return false;
        }
        ps_http_async_abort(&spools->job);
        spools->busy = false;
        spools->next_ms = now + PS_SPOOLS_RETRY_MS;
        if (error == PS_ERR_AUTH)
            return publish_disabled(spools, out_spools);
        if (spools->have_status) {
            ps_spools combined;
            combine(&combined, &spools->status, &spools->spools);
            return publish(spools, &combined, out_spools);
        }
        return false;
    }
    if (!live || spools->busy || now < spools->next_ms)
        return false;
    start_status(spools, now);
    return false;
}

void ps_app_spools_close(ps_app_spools *spools) {
    if (spools != NULL)
        ps_http_async_abort(&spools->job);
}
