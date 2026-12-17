/*
 * Purpose: Declares the bounded, non-blocking HTTP/1.1 GET client.
 * Ownership: Caller owns request/response storage; the client owns only sockets.
 * Threading: Each call is self-contained; no shared globals or worker threads.
 * Lifetime: Response body is copied into the caller's fixed buffer.
 * Related: net/ps_url.h, net/ps_moonraker.h.
 */
#ifndef PS_HTTP_H
#define PS_HTTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "net/ps_url.h"

#define PS_HTTP_MAX_BODY 32768
#define PS_HTTP_MAX_HEADER 8192
#define PS_HTTP_MAX_REQUEST 512
#define PS_HTTP_MAX_PATH 256
#define PS_HTTP_MAX_TOKEN 128
#define PS_HTTP_CONTENT_TYPE_MAX 64
#define PS_HTTP_MAX_RAW (PS_HTTP_MAX_BODY + PS_HTTP_MAX_HEADER + 2)

typedef struct ps_http_timeouts {
    uint32_t connect_ms;
    uint32_t write_ms;
    uint32_t read_ms;
    uint32_t total_ms;
} ps_http_timeouts;

typedef struct ps_http_response {
    int status;
    bool has_content_length;
    size_t content_length;
    size_t body_length;
    char content_type[PS_HTTP_CONTENT_TYPE_MAX];
    char body[PS_HTTP_MAX_BODY + 1];
} ps_http_response;

void ps_http_timeouts_default(ps_http_timeouts *timeouts);
/* Clears response metadata without touching the full body buffer. */
void ps_http_response_reset(ps_http_response *response);
/* Validates a bearer token: NULL/empty allowed; rejects CR/LF and overflow. */
bool ps_http_token_valid(const char *token, size_t capacity);
ps_err_t ps_http_get(const ps_url *url, const char *path, const char *token,
                     const ps_http_timeouts *timeouts, ps_http_response *response);

#endif
