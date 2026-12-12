/*
 * Purpose: Declares incremental non-blocking TCP connect helpers for ps_ws.
 * Ownership: Pure helpers; the caller owns the returned descriptor.
 * Threading: Non-blocking; no globals and no polling loops.
 * Lifetime: No allocation; addresses come from the caller's ps_url.
 * Related: net/ps_ws_handshake.c, net/ps_http_connect.c.
 */
#ifndef PS_WS_INTERNAL_H
#define PS_WS_INTERNAL_H

#include "core/ps_err.h"
#include "net/ps_url.h"

ps_err_t ps_ws_connect_start(const ps_url *url, int *out_fd);
ps_err_t ps_ws_connect_poll(int fd);
ps_err_t ps_ws_validate_upgrade(const char *headers, const char *key);

#endif /* PS_WS_INTERNAL_H */
