/*
 * Purpose: Parses bounded http:// and tier-gated https:// printer base URLs without DNS/allocation.
 * Ownership: Parsed values are copied into caller storage.
 * Threading: Pure functions; reentrant and thread-safe.
 * Lifetime: No retained pointers; caller owns the ps_url value.
 * Related: net/ps_http.h, probe/ps_probe.c.
 */
#ifndef PS_URL_H
#define PS_URL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_URL_HOST_MAX 64

typedef struct ps_url {
    char host[PS_URL_HOST_MAX];
    uint16_t port;
    bool tls;
} ps_url;

ps_err_t ps_url_parse(const char *text, ps_url *url);
bool ps_url_supported_host(const char *host);
/* HTTP-only origin for media advertised by Moonraker. DNS is resolved separately. */
ps_err_t ps_url_parse_camera_origin(const char *text, ps_url *url);
bool ps_url_format_host(const ps_url *url, char *out, size_t capacity);

#endif
