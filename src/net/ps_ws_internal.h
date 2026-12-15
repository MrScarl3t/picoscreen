/*
 * Purpose: Declares incremental plaintext non-blocking TCP connect helpers for ps_ws.
 * Ownership: Pure helpers; the caller owns the returned descriptor.
 * Threading: Non-blocking; no globals and no polling loops.
 * Lifetime: No allocation; addresses come from the caller's ps_url.
 * Related: net/ps_ws_handshake.c, net/ps_http_connect.c.
 *
 * Plaintext ws:// only: ps_ws_connect_start rejects ps_url.tls URLs with
 * PS_ERR_UNSUPPORTED before creating a socket (no WSS downgrade path).
 */
#ifndef PS_WS_INTERNAL_H
#define PS_WS_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "net/ps_url.h"

/* Returns PS_ERR_UNSUPPORTED for TLS URLs without opening a socket. */
ps_err_t ps_ws_connect_start(const ps_url *url, int *out_fd);
ps_err_t ps_ws_connect_poll(int fd);
ps_err_t ps_ws_validate_upgrade(const char *headers, const char *key);
/* Fills bytes from getrandom() with a /dev/urandom fallback; never predicts. */
ps_err_t ps_ws_random_bytes(uint8_t *out, size_t length);

#endif /* PS_WS_INTERNAL_H */
