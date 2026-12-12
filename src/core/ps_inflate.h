/*
 * Purpose: Declares a bounded zlib/DEFLATE decoder for PNG IDAT streams.
 * Ownership: Caller owns the decoder state (including its 32 KiB window).
 * Threading: One decoder instance per stream; no global mutable state.
 * Lifetime: Decoder state must outlive the call; sink writes caller storage.
 * Related: core/ps_thumb_cache.c, core/ps_png_decode.c.
 */
#ifndef PS_INFLATE_H
#define PS_INFLATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_INFLATE_WINDOW 32768u

typedef bool (*ps_inflate_sink)(void *context, const uint8_t *data, size_t length);

typedef struct ps_inflate {
    uint8_t window[PS_INFLATE_WINDOW];
    size_t window_pos;
    size_t window_len;
    const uint8_t *input;
    size_t input_length;
    size_t input_pos;
    uint32_t bit_buffer;
    unsigned bit_count;
    uint32_t adler_a;
    uint32_t adler_b;
    size_t produced;
    bool failed;
} ps_inflate;

ps_err_t ps_inflate_zlib(const uint8_t *input, size_t length, ps_inflate *state,
                         ps_inflate_sink sink, void *context, size_t *output_length);

#endif /* PS_INFLATE_H */
