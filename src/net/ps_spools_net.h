/*
 * Purpose: Declares bounded Spoolman status, spool-list, and active-id fetchers/parsers.
 * Ownership: Caller owns fetcher and destination models; no heap is retained.
 * Threading: Blocking poll-deadline calls; one fetcher per owner thread.
 * Lifetime: Responses are stack bounded and copied into fixed models.
 * Related: core/ps_spools.h, net/ps_http.h, net/ps_json.h.
 */
#ifndef PS_SPOOLS_NET_H
#define PS_SPOOLS_NET_H

#include <stddef.h>

#include "core/ps_err.h"
#include "core/ps_spools.h"
#include "net/ps_http.h"
#include "net/ps_url.h"

typedef struct ps_spools_fetcher {
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_http_timeouts timeouts;
} ps_spools_fetcher;

void ps_spools_fetcher_init(ps_spools_fetcher *fetcher);
ps_err_t ps_spools_fetcher_configure(ps_spools_fetcher *fetcher, const char *url, const char *token,
                                     const ps_http_timeouts *timeouts);
/* 404 disables the module and returns PS_ERR_UNSUPPORTED. */
ps_err_t ps_spools_fetch_status(ps_spools_fetcher *fetcher, ps_spools *spools);
ps_err_t ps_spools_fetch_spool_id(ps_spools_fetcher *fetcher, ps_spools *spools);

/* Parses Moonraker status JSON; result spoolman_connected marks availability. */
ps_err_t ps_parse_spoolman_status(char *json, size_t length, ps_spools *spools);
/* Parses Moonraker spoolman/proxy /v1/spool JSON (bare list or {result:[...]}). */
ps_err_t ps_parse_spoolman_spools(char *json, size_t length, ps_spools *spools);
ps_err_t ps_parse_spoolman_spool_id(char *json, size_t length, ps_spools *spools);

#endif /* PS_SPOOLS_NET_H */
