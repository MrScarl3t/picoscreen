/*
 * Purpose: Declares the bounded PNG-to-RGB565A8 thumbnail decoder and scratch.
 * Ownership: Caller owns scratch and output buffers; decoder retains nothing.
 * Threading: Not reentrant per scratch; use one scratch per owner thread.
 * Lifetime: Scratch is reusable; decoded tiles are written into caller output.
 * Related: core/ps_inflate.h, core/ps_thumb_cache.c.
 */
#ifndef PS_PNG_DECODE_H
#define PS_PNG_DECODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_budget.h"
#include "core/ps_err.h"
#include "core/ps_inflate.h"

#if PS_TIER_ID <= 2
#define PS_THUMB_TILE 64
#elif PS_TIER_ID == 3
#define PS_THUMB_TILE 80
#else
#define PS_THUMB_TILE 96
#endif

#if PS_TIER_ID <= 1
#define PS_PNG_SRC_MAX 0
#define PS_PNG_COMPRESSED_MAX 0
#elif PS_TIER_ID == 2
#define PS_PNG_SRC_MAX 512
#define PS_PNG_COMPRESSED_MAX 65536
#elif PS_TIER_ID == 3
#define PS_PNG_SRC_MAX 512
#define PS_PNG_COMPRESSED_MAX 98304
#else
#define PS_PNG_SRC_MAX 512
#define PS_PNG_COMPRESSED_MAX 131072
#endif

#if PS_TIER_ID >= 2
typedef struct ps_png_scratch {
    uint8_t compressed[PS_PNG_COMPRESSED_MAX];
    uint8_t rows[2][PS_PNG_SRC_MAX * 4 + 1];
    uint8_t palette[256 * 3];
    uint8_t trns[256];
    uint32_t h_r[PS_THUMB_TILE];
    uint32_t h_g[PS_THUMB_TILE];
    uint32_t h_b[PS_THUMB_TILE];
    uint32_t h_a[PS_THUMB_TILE];
    uint64_t acc_r[PS_THUMB_TILE];
    uint64_t acc_g[PS_THUMB_TILE];
    uint64_t acc_b[PS_THUMB_TILE];
    uint32_t acc_a[PS_THUMB_TILE];
    uint16_t palette_entries;
    uint16_t trns_length;
    bool seen_plte;
    ps_inflate inflate;
} ps_png_scratch;
#else
typedef struct ps_png_scratch ps_png_scratch;
#endif

ps_err_t ps_png_decode_rgb565a8(const uint8_t *png, size_t length, uint8_t *pixels, uint16_t width,
                                uint16_t height, ps_png_scratch *scratch);

#endif /* PS_PNG_DECODE_H */
