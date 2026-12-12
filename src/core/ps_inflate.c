/*
 * Purpose: Implements a bounded DEFLATE and zlib decoder with a fixed window.
 * Ownership: All state lives in the caller-owned ps_inflate plus static tables.
 * Threading: One stream per state; tables are read-only and shareable.
 * Lifetime: No allocation; sink callbacks write caller buffers during the call.
 * Related: core/ps_inflate.h, core/ps_thumb_cache.c.
 */
#include "core/ps_inflate.h"

#include <string.h>

typedef struct ps_huffman {
    uint16_t counts[16];
    uint16_t symbols[288];
} ps_huffman;

static int bits(ps_inflate *state, unsigned need) {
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

static void align_bits(ps_inflate *state) {
    unsigned drop = state->bit_count & 7u;
    state->bit_buffer >>= drop;
    state->bit_count -= drop;
}

static void build_huffman(ps_huffman *huffman, const uint8_t *lengths, size_t count) {
    uint16_t offsets[16];
    size_t symbol;
    unsigned length;
    memset(huffman, 0, sizeof(*huffman));
    for (symbol = 0; symbol < count; symbol++) {
        huffman->counts[lengths[symbol]]++;
    }
    huffman->counts[0] = 0;
    offsets[0] = 0;
    for (length = 1; length < 16; length++) {
        offsets[length] = (uint16_t)(offsets[length - 1] + huffman->counts[length - 1]);
    }
    for (symbol = 0; symbol < count; symbol++) {
        if (lengths[symbol] != 0) {
            huffman->symbols[offsets[lengths[symbol]]++] = (uint16_t)symbol;
        }
    }
}

static int decode_symbol(ps_inflate *state, const ps_huffman *huffman) {
    int code = 0;
    int first = 0;
    int index = 0;
    unsigned length;
    for (length = 1; length <= 15; length++) {
        int count;
        code |= bits(state, 1);
        count = huffman->counts[length];
        if (code - count < first) {
            return huffman->symbols[index + (code - first)];
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    state->failed = true;
    return 0;
}

static bool emit_byte(ps_inflate *state, ps_inflate_sink sink, void *context, uint8_t byte) {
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
    state->adler_a = (state->adler_a + byte) % 65521u;
    state->adler_b = (state->adler_b + state->adler_a) % 65521u;
    state->produced++;
    return true;
}

static bool copy_distance(ps_inflate *state, ps_inflate_sink sink, void *context, size_t distance,
                          size_t length) {
    size_t index;
    size_t source;
    if (distance == 0 || distance > state->window_len) {
        state->failed = true;
        return false;
    }
    source = (state->window_pos + PS_INFLATE_WINDOW - distance) % PS_INFLATE_WINDOW;
    for (index = 0; index < length; index++) {
        if (!emit_byte(state, sink, context, state->window[source])) {
            return false;
        }
        source = (source + 1) % PS_INFLATE_WINDOW;
    }
    return true;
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

static bool fixed_block(ps_inflate *state, ps_inflate_sink sink, void *context) {
    static const uint16_t LENGTH_BASE[29] = {3,  4,  5,  6,   7,   8,   9,   10,  11, 13,
                                             15, 17, 19, 23,  27,  31,  35,  43,  51, 59,
                                             67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t LENGTH_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                             2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t DIST_BASE[30] = {
        1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t DIST_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                           6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    uint8_t lengths[288];
    ps_huffman literals;
    ps_huffman distances;
    size_t index;
    for (index = 0; index < 144; index++) {
        lengths[index] = 8;
    }
    for (; index < 256; index++) {
        lengths[index] = 9;
    }
    for (; index < 280; index++) {
        lengths[index] = 7;
    }
    for (; index < 288; index++) {
        lengths[index] = 8;
    }
    build_huffman(&literals, lengths, 288);
    memset(lengths, 5, 32);
    build_huffman(&distances, lengths, 32);
    for (;;) {
        int symbol = decode_symbol(state, &literals);
        if (state->failed) {
            return false;
        }
        if (symbol < 256) {
            if (!emit_byte(state, sink, context, (uint8_t)symbol)) {
                return false;
            }
        } else if (symbol == 256) {
            return true;
        } else if (symbol <= 285) {
            unsigned slot = (unsigned)symbol - 257u;
            size_t length = LENGTH_BASE[slot] + (size_t)bits(state, LENGTH_EXTRA[slot]);
            int dist_symbol = decode_symbol(state, &distances);
            size_t distance;
            if (state->failed || dist_symbol < 0 || dist_symbol >= 30) {
                state->failed = true;
                return false;
            }
            distance = DIST_BASE[dist_symbol] + (size_t)bits(state, DIST_EXTRA[dist_symbol]);
            if (state->failed || !copy_distance(state, sink, context, distance, length)) {
                return false;
            }
        } else {
            state->failed = true;
            return false;
        }
    }
}

static bool dynamic_block(ps_inflate *state, ps_inflate_sink sink, void *context) {
    static const uint8_t ORDER[19] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                      11, 4,  12, 3, 13, 2, 14, 1, 15};
    uint8_t lengths[320];
    uint8_t code_lengths[19];
    ps_huffman code_tree;
    ps_huffman literals;
    ps_huffman distances;
    unsigned literal_count;
    unsigned distance_count;
    unsigned code_count;
    size_t index;
    unsigned value;
    literal_count = (unsigned)bits(state, 5) + 257u;
    distance_count = (unsigned)bits(state, 5) + 1u;
    code_count = (unsigned)bits(state, 4) + 4u;
    if (state->failed || literal_count > 286 || distance_count > 32) {
        state->failed = true;
        return false;
    }
    memset(code_lengths, 0, sizeof(code_lengths));
    for (index = 0; index < code_count; index++) {
        code_lengths[ORDER[index]] = (uint8_t)bits(state, 3);
    }
    build_huffman(&code_tree, code_lengths, 19);
    index = 0;
    while (index < literal_count + distance_count) {
        int symbol = decode_symbol(state, &code_tree);
        if (state->failed) {
            return false;
        }
        if (symbol < 16) {
            lengths[index++] = (uint8_t)symbol;
        } else if (symbol == 16) {
            unsigned repeat = (unsigned)bits(state, 2) + 3u;
            if (index == 0 || repeat > literal_count + distance_count - index) {
                state->failed = true;
                return false;
            }
            value = lengths[index - 1];
            while (repeat-- != 0) {
                lengths[index++] = (uint8_t)value;
            }
        } else if (symbol == 17 || symbol == 18) {
            unsigned repeat =
                symbol == 17 ? (unsigned)bits(state, 3) + 3u : (unsigned)bits(state, 7) + 11u;
            if (repeat > literal_count + distance_count - index) {
                state->failed = true;
                return false;
            }
            while (repeat-- != 0) {
                lengths[index++] = 0;
            }
        } else {
            state->failed = true;
            return false;
        }
    }
    build_huffman(&literals, lengths, literal_count);
    build_huffman(&distances, lengths + literal_count, distance_count);
    for (;;) {
        int symbol = decode_symbol(state, &literals);
        if (state->failed) {
            return false;
        }
        if (symbol < 256) {
            if (!emit_byte(state, sink, context, (uint8_t)symbol)) {
                return false;
            }
        } else if (symbol == 256) {
            return true;
        } else if (symbol <= 285) {
            static const uint16_t LENGTH_BASE[29] = {3,  4,  5,  6,   7,   8,   9,   10,  11, 13,
                                                     15, 17, 19, 23,  27,  31,  35,  43,  51, 59,
                                                     67, 83, 99, 115, 131, 163, 195, 227, 258};
            static const uint8_t LENGTH_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                     2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
            static const uint16_t DIST_BASE[30] = {1,    2,    3,    4,     5,     7,    9,    13,
                                                   17,   25,   33,   49,    65,    97,   129,  193,
                                                   257,  385,  513,  769,   1025,  1537, 2049, 3073,
                                                   4097, 6145, 8193, 12289, 16385, 24577};
            static const uint8_t DIST_EXTRA[30] = {0, 0, 0,  0,  1,  1,  2,  2,  3,  3,
                                                   4, 4, 5,  5,  6,  6,  7,  7,  8,  8,
                                                   9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
            unsigned slot = (unsigned)symbol - 257u;
            size_t length = LENGTH_BASE[slot] + (size_t)bits(state, LENGTH_EXTRA[slot]);
            int dist_symbol = decode_symbol(state, &distances);
            size_t distance;
            if (state->failed || dist_symbol < 0 || dist_symbol >= 30) {
                state->failed = true;
                return false;
            }
            distance = DIST_BASE[dist_symbol] + (size_t)bits(state, DIST_EXTRA[dist_symbol]);
            if (state->failed || !copy_distance(state, sink, context, distance, length)) {
                return false;
            }
        } else {
            state->failed = true;
            return false;
        }
    }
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
                (void)fixed_block(state, sink, context);
            } else if (type == 2) {
                (void)dynamic_block(state, sink, context);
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
