/*
 * Purpose: Fetches bounded Spoolman status and active spool ids over blocking HTTP GET.
 * Ownership: Caller owns fetcher and models; this module retains nothing.
 * Threading: Blocking poll-deadline calls; one fetcher per owner thread.
 * Lifetime: Stack responses copied into fixed models by parsers in ps_spools_parse.c.
 * Related: net/ps_spools_net.h, net/ps_spools_parse.c, net/ps_http.h.
 */
#include "net/ps_spools_net.h"

#include <string.h>

static void copy_text(char *out, size_t capacity, const char *text) {
    size_t length;
    if (out == NULL || capacity == 0)
        return;
    out[0] = '\0';
    if (text == NULL)
        return;
    length = strlen(text);
    if (length >= capacity)
        length = capacity - 1;
    memcpy(out, text, length);
    out[length] = '\0';
}

static ps_err_t request(ps_spools_fetcher *fetcher, const char *path, ps_http_response *response) {
    ps_err_t error = ps_http_get(&fetcher->url, path, fetcher->token, &fetcher->timeouts, response);
    if (error == PS_ERR_HTTP && (response->status == 401 || response->status == 403))
        return PS_ERR_AUTH;
    return error;
}

void ps_spools_fetcher_init(ps_spools_fetcher *fetcher) {
    if (fetcher == NULL)
        return;
    memset(fetcher, 0, sizeof(*fetcher));
    ps_http_timeouts_default(&fetcher->timeouts);
}

ps_err_t ps_spools_fetcher_configure(ps_spools_fetcher *fetcher, const char *url, const char *token,
                                     const ps_http_timeouts *timeouts) {
    ps_err_t error;
    if (fetcher == NULL || url == NULL)
        return PS_ERR_INVALID;
    if (!ps_http_token_valid(token, sizeof(fetcher->token)))
        return PS_ERR_INVALID;
    error = ps_url_parse(url, &fetcher->url);
    if (error != PS_OK)
        return error;
    copy_text(fetcher->token, sizeof(fetcher->token), token);
    if (timeouts != NULL)
        fetcher->timeouts = *timeouts;
    return PS_OK;
}

ps_err_t ps_spools_fetch_status(ps_spools_fetcher *fetcher, ps_spools *spools) {
    ps_http_response response;
    ps_err_t error;
    if (fetcher == NULL || spools == NULL)
        return PS_ERR_INVALID;
    error = request(fetcher, "/server/spoolman/status", &response);
    if (error != PS_OK)
        return error == PS_ERR_HTTP && response.status == 404 ? PS_ERR_UNSUPPORTED : error;
    return ps_parse_spoolman_status(response.body, response.body_length, spools);
}

ps_err_t ps_spools_fetch_spool_id(ps_spools_fetcher *fetcher, ps_spools *spools) {
    ps_http_response response;
    ps_err_t error;
    if (fetcher == NULL || spools == NULL)
        return PS_ERR_INVALID;
    error = request(fetcher, "/server/spoolman/spool_id", &response);
    if (error != PS_OK)
        return error == PS_ERR_HTTP && response.status == 404 ? PS_ERR_UNSUPPORTED : error;
    return ps_parse_spoolman_spool_id(response.body, response.body_length, spools);
}
