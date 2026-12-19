/*
 * Purpose: Implements a bounded DEFLATE and zlib decoder with a fixed window.
 * Ownership: All state lives in the caller-owned ps_inflate plus static tables.
 * Threading: One stream per state; tables are read-only and shareable.
 * Lifetime: No allocation; sink callbacks write caller buffers during the call.
 * Related: core/ps_inflate.h, core/ps_thumb_cache.c.
 */
#include "core/ps_inflate_internal.h"

#include <string.h>

static void align_bits(ps_inflate *state) {
    unsigned drop = state->bit_count & 7u;
    state->bit_buffer >>= drop;
    state->bit_count -= drop;
}

static bool stored_block(ps_inflate *state, ps_inflate_sink sink, void *context) {
    unsigned length;
    unsigned complement;
    size_t index;
    align_bits(state);
    length = (unsigned)bits(state, 16);
    complement = (unsigned)bits(state, 16);
    if (state->failed || (length ^ 0xFFFFu) != complement) {
        state->failed = true;
        return false;
    }
    for (index = 0; index < length; index++) {
        int byte = bits(state, 8);
        if (state->failed || !emit_byte(state, sink, context, (uint8_t)byte)) {
            return false;
        }
    }
    return true;
}

ps_err_t ps_inflate_zlib(const uint8_t *input, size_t length, ps_inflate *state,
                         ps_inflate_sink sink, void *context, size_t *output_length) {
    unsigned cmf;
    unsigned flg;
    bool final = false;
    if (input == NULL || state == NULL || sink == NULL || length < 6) {
        return PS_ERR_INVALID;
    }
    memset(state, 0, sizeof(*state));
    state->input = input;
    state->input_length = length;
    state->adler_a = 1;
    cmf = input[0];
    flg = input[1];
    if ((cmf & 0x0Fu) != 8 || (cmf >> 4) > 7 || ((cmf << 8) + flg) % 31u != 0 ||
        (flg & 0x20u) != 0) {
        return PS_ERR_PROTOCOL;
    }
    state->input_pos = 2;
    while (!final && !state->failed) {
        final = bits(state, 1) != 0;
        {
            unsigned type = (unsigned)bits(state, 2);
            if (state->failed) {
                break;
            }
            if (type == 0) {
                (void)stored_block(state, sink, context);
            } else if (type == 1) {
                (void)ps_inflate_fixed_block(state, sink, context);
            } else if (type == 2) {
                (void)ps_inflate_dynamic_block(state, sink, context);
            } else {
                state->failed = true;
            }
        }
    }
    if (state->failed) {
        return PS_ERR_PROTOCOL;
    }
    align_bits(state);
    {
        uint32_t expected = 0;
        unsigned index;
        for (index = 0; index < 4; index++) {
            expected = (expected << 8) | (uint32_t)bits(state, 8);
        }
        if (state->failed || expected != ((state->adler_b << 16) | state->adler_a)) {
            return PS_ERR_PROTOCOL;
        }
    }
    if (output_length != NULL) {
        *output_length = state->produced;
    }
    return PS_OK;
}
