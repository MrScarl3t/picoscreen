/*
 * Purpose: Parses bounded http:// printer base URLs without DNS or allocation.
 * Ownership: Parsed values are copied into caller storage.
 * Threading: Pure functions; reentrant and thread-safe.
 * Lifetime: No retained pointers; caller owns the ps_url value.
 * Related: net/ps_http.h, probe/ps_probe.c.
 */
#ifndef PS_URL_H
#define PS_URL_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_URL_HOST_MAX 64

typedef struct ps_url {
    char host[PS_URL_HOST_MAX];
    uint16_t port;
} ps_url;

ps_err_t ps_url_parse(const char *text, ps_url *url);
bool ps_url_supported_host(const char *host);

#endif
