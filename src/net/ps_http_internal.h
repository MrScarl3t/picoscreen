/*
 * Purpose: Shares bounded HTTP helper contracts between transport source files.
 * Ownership: Internal to src/net; no external consumer should include this.
 * Threading: Helpers are stateless and safe for one request at a time.
 * Lifetime: No allocation; callers own all buffers and descriptors.
 * Related: net/ps_http.c, net/ps_http_connect.c, net/ps_http_parse.c.
 */
#ifndef PS_HTTP_INTERNAL_H
#define PS_HTTP_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "net/ps_http.h"

#define PS_HTTP_MAX_RAW (PS_HTTP_MAX_BODY + PS_HTTP_MAX_HEADER + 2)

int64_t ps_http_deadline_after(int64_t now, uint32_t timeout_ms, int64_t total_deadline);
int ps_http_poll_ready(int fd, short events, int64_t deadline);
ps_err_t ps_http_connect(const ps_url *url, const ps_http_timeouts *timeouts,
                         int64_t total_deadline, int *out_fd);
ps_err_t ps_http_parse_headers(const char *raw, size_t header_length, ps_http_response *response,
                               bool *chunked);
ps_err_t ps_http_decode_chunked(const char *body, size_t length, ps_http_response *response);

#endif
