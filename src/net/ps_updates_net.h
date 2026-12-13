/*
 * Purpose: Declares bounded update-manager and power-device fetchers/parsers.
 * Ownership: Caller owns fetcher and destination models; no heap retained.
 * Threading: Blocking poll-deadline calls; one fetcher per owner thread.
 * Lifetime: Responses are stack bounded and copied into fixed models.
 * Related: core/ps_updates.h, net/ps_http.h, net/ps_json.h.
 */
#ifndef PS_UPDATES_NET_H
#define PS_UPDATES_NET_H

#include <stddef.h>

#include "core/ps_err.h"
#include "core/ps_updates.h"
#include "net/ps_http.h"
#include "net/ps_url.h"

typedef struct ps_updates_fetcher {
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_http_timeouts timeouts;
} ps_updates_fetcher;

void ps_updates_fetcher_init(ps_updates_fetcher *fetcher);
ps_err_t ps_updates_fetcher_configure(ps_updates_fetcher *fetcher, const char *url,
                                      const char *token, const ps_http_timeouts *timeouts);
/* 404 disables the panel and returns PS_ERR_UNSUPPORTED. */
ps_err_t ps_updates_fetch_status(ps_updates_fetcher *fetcher, ps_update_status *updates);
ps_err_t ps_updates_fetch_power(ps_updates_fetcher *fetcher, ps_power_devices *power);

ps_err_t ps_parse_update_status(char *json, size_t length, ps_update_status *updates);
ps_err_t ps_parse_power_devices(char *json, size_t length, ps_power_devices *power);

#endif /* PS_UPDATES_NET_H */
