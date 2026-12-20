/*
 * Purpose: Shares DEFLATE bit and output primitives between block decoders.
 * Ownership: Mutates the caller-owned inflate state and sink context.
 * Threading: One stream per state, no mutable shared storage.
 * Lifetime: No allocation; sink receives bytes during the call.
 * Related: core/ps_inflate.c, core/ps_inflate_huffman.c.
 */
#ifndef PS_INFLATE_INTERNAL_H
#define PS_INFLATE_INTERNAL_H

#include "core/ps_inflate.h"

bool ps_inflate_fixed_block(ps_inflate *state, ps_inflate_sink sink, void *context);
bool ps_inflate_dynamic_block(ps_inflate *state, ps_inflate_sink sink, void *context);

static inline int bits(ps_inflate *state, unsigned need) {
    uint32_t value;
    while (state->bit_count < need) {
        if (state->input_pos >= state->input_length) {
            state->failed = true;
            return 0;
        }
        state->bit_buffer |= (uint32_t)state->input[state->input_pos++] << state->bit_count;
        state->bit_count += 8;
    }
    value = state->bit_buffer & ((1u << need) - 1u);
    state->bit_buffer >>= need;
    state->bit_count -= need;
    return (int)value;
}

static inline bool emit_byte(ps_inflate *state, ps_inflate_sink sink, void *context, uint8_t byte) {
    if (!sink(context, &byte, 1)) {
        state->failed = true;
        return false;
    }
    state->window[state->window_pos++] = byte;
    if (state->window_pos == PS_INFLATE_WINDOW) {
        state->window_pos = 0;
    }
    if (state->window_len < PS_INFLATE_WINDOW) {
        state->window_len++;
    }
    state->adler_a += byte;
    if (state->adler_a >= 65521u)
        state->adler_a -= 65521u;
    state->adler_b += state->adler_a;
    if (state->adler_b >= 65521u)
        state->adler_b -= 65521u;
    state->produced++;
    return true;
}

#endif /* PS_INFLATE_INTERNAL_H */
