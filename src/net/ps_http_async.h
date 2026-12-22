/*
 * Purpose: Declares a non-blocking HTTP GET/POST state machine for the poll loop.
 * Ownership: Caller owns the state and the response buffer it fills.
 * Threading: Driven by one poll() loop; no background work.
 * Lifetime: begin/abort bound one descriptor; buffers are fixed-size members.
 * Related: net/ps_http.c, net/ps_http_connect.c, app/ps_app_files.c.
 */
#ifndef PS_HTTP_ASYNC_H
#define PS_HTTP_ASYNC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "net/ps_http.h"
#include "net/ps_http_chunk.h"
#include "net/ps_tls.h"
#include "net/ps_url.h"

typedef enum ps_http_async_state {
    PS_HTTP_ASYNC_IDLE = 0,
    PS_HTTP_ASYNC_CONNECTING,
    PS_HTTP_ASYNC_HANDSHAKE,
    PS_HTTP_ASYNC_SENDING,
    PS_HTTP_ASYNC_RECEIVING
} ps_http_async_state;

typedef struct ps_http_async {
    int fd;
    ps_http_async_state state;
    ps_tls_conn tls;
    ps_err_t error;
    int64_t deadline_ms;
    char request[PS_HTTP_MAX_REQUEST];
    size_t request_length;
    size_t request_sent;
    size_t post_length;
    size_t post_sent;
    char raw[PS_HTTP_MAX_RAW];
    size_t raw_length;
    size_t header_length;
    bool header_ready;
    bool chunked;
    ps_http_chunk_cursor chunks;
    /* Parsed response metadata stays with the job between receive steps. */
    unsigned char response_header[offsetof(ps_http_response, body)];
} ps_http_async;

/* Initializes an unused or idle job; call before first begin(). */
void ps_http_async_reset(ps_http_async *job);
/* Starts a GET; returns immediately with a non-blocking fd in progress. */
ps_err_t ps_http_async_begin(ps_http_async *job, const ps_url *url, const char *path,
                             const char *token, const ps_http_timeouts *timeouts);
/* Connects to a resolved numeric address while preserving the original HTTP authority. */
ps_err_t ps_http_async_begin_address(ps_http_async *job, const ps_url *url, const ps_url *address,
                                     const char *path, const char *token,
                                     const ps_http_timeouts *timeouts);
/* Starts a JSON POST with a bounded body; non-blocking like begin(). */
ps_err_t ps_http_async_begin_post(ps_http_async *job, const ps_url *url, const char *path,
                                  const char *content_type, const char *body, size_t body_length,
                                  const char *token, const ps_http_timeouts *timeouts);
/* Poll events to wait for; 0 when idle. */
short ps_http_async_events(const ps_http_async *job);
/* Absolute deadline enforced by step(). */
int64_t ps_http_async_deadline(const ps_http_async *job);
bool ps_http_async_active(const ps_http_async *job);
/* Advances after poll readiness; true once finished (check ps_http_async_error).
 * Serial calls can share a response buffer. Consume each result before the next call. */
bool ps_http_async_step(ps_http_async *job, ps_http_response *response);
/* Use the same caller-owned buffer on every tick of a large GET. Capacity includes
 * PS_HTTP_MAX_HEADER + 2 bytes of framing space. On success body points into this buffer
 * for response->body_length bytes. The fixed response->body is unused. */
bool ps_http_async_step_buffered(ps_http_async *job, ps_http_response *response, char *buffer,
                                 size_t capacity, const char **body);
/* Like buffered GET, except a reader can finish as soon as its bounded prefix is complete.
 * The decoded prefix grows monotonically across calls. PS_ERR_INCOMPLETE requests more bytes. */
typedef ps_err_t (*ps_http_prefix_reader)(const ps_http_response *response, const char *buffer,
                                          size_t length, void *ctx);
bool ps_http_async_step_prefix(ps_http_async *job, ps_http_response *response, char *buffer,
                               size_t capacity, ps_http_prefix_reader reader, void *ctx);
ps_err_t ps_http_async_error(const ps_http_async *job);
/* Closes the descriptor and returns the state to IDLE. */
void ps_http_async_abort(ps_http_async *job);

#endif /* PS_HTTP_ASYNC_H */
