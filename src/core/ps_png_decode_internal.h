/*
 * Purpose: Internal declarations shared by PNG chunk parsing and pixel filtering.
 * Ownership: Caller owns ps_png_sink and all scratch/output buffers it aliases.
 * Threading: One sink per inflate stream; no mutable global state.
 * Lifetime: A sink lives for one decode call; pointers must outlive it.
 * Related: core/ps_png_decode.h, core/ps_png_decode.c, core/ps_png_pixels.c.
 */
#ifndef PS_PNG_DECODE_INTERNAL_H
#define PS_PNG_DECODE_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_png_decode.h"

#if PS_TIER_ID >= 2
typedef struct ps_png_sink {
    ps_png_scratch *scratch;
    uint8_t *pixels;
    uint16_t width;
    uint16_t height;
    uint16_t source_width;
    uint16_t source_height;
    uint8_t color_type;
    uint8_t channels;
    size_t stride;
    size_t fill;
    size_t row;
    int16_t acc_row;
    bool ok;
} ps_png_sink;

bool ps_png_row_sink(void *context, const uint8_t *data, size_t length);
#endif

#endif /* PS_PNG_DECODE_INTERNAL_H */
