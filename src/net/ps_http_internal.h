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
#include "net/ps_http_chunk.h"
#include "net/ps_tls.h"

int64_t ps_http_deadline_after(int64_t now, uint32_t timeout_ms, int64_t total_deadline);
int ps_http_poll_ready(int fd, short events, int64_t deadline);
/* Creates a non-blocking socket and starts connect() without waiting. */
ps_err_t ps_http_open_socket(const ps_url *url, int *out_fd);
/* Completes a started connect(); call once the fd is POLLOUT. */
ps_err_t ps_http_finish_connect(int fd);
bool ps_http_safe_text(const char *text, size_t capacity);
ps_err_t ps_http_build_request(const ps_url *url, const char *path, const char *token,
                               char *request, size_t capacity, size_t *length);
/* Connects TCP and, when url->tls, completes TLS verification into tls. */
ps_err_t ps_http_connect(const ps_url *url, const ps_http_timeouts *timeouts,
                         int64_t total_deadline, int *out_fd, ps_tls_conn *tls);
ps_err_t ps_http_parse_headers(const char *raw, size_t header_length, ps_http_response *response,
                               bool *chunked, size_t body_limit);
/* Progress through an append-only body. Output may alias body, or be NULL to check framing only. */
ps_err_t ps_http_read_chunk_prefix(ps_http_chunk_cursor *cursor, char *body, size_t length,
                                   size_t body_limit);
ps_err_t ps_http_read_chunks(ps_http_chunk_cursor *cursor, const char *body, size_t length,
                             char *output, size_t body_limit);
ps_err_t ps_http_decode_chunked(const char *body, size_t length, ps_http_response *response);

#endif
