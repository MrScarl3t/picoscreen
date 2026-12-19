/*
 * Purpose: Decodes fixed and dynamic DEFLATE Huffman blocks.
 * Ownership: Mutates the caller-owned inflate state and sink context.
 * Threading: One stream per state; tables are read-only.
 * Lifetime: No allocation; Huffman tables reside on the stack.
 * Related: core/ps_inflate.c, core/ps_inflate_internal.h.
 */
#include "core/ps_inflate_internal.h"

#include <string.h>

typedef struct ps_huffman {
    uint16_t counts[16];
    uint16_t symbols[288];
} ps_huffman;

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

bool ps_inflate_fixed_block(ps_inflate *state, ps_inflate_sink sink, void *context) {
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

bool ps_inflate_dynamic_block(ps_inflate *state, ps_inflate_sink sink, void *context) {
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
