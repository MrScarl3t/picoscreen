/*
 * Purpose: Tracks response chunk framing across partial reads.
 * Ownership: HTTP transport owns one cursor per request.
 * Threading: Single request owner advances each cursor.
 * Lifetime: Zero-initialize before reading the first chunk.
 * Related: net/ps_http_internal.h, net/ps_http_async.h.
 */
#ifndef PS_HTTP_CHUNK_H
#define PS_HTTP_CHUNK_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    PS_HTTP_CHUNK_SIZE,
    PS_HTTP_CHUNK_EXTENSION,
    PS_HTTP_CHUNK_DATA,
    PS_HTTP_CHUNK_TRAILER,
    PS_HTTP_CHUNK_DONE,
} ps_http_chunk_phase;

typedef struct {
    size_t cursor;
    size_t chunk_size;
    size_t output_length;
    ps_http_chunk_phase phase;
    bool has_digit;
    bool has_trailer_text;
} ps_http_chunk_cursor;

#endif /* PS_HTTP_CHUNK_H */
