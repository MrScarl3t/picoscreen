#include "core/ps_png_decode_internal.h"
#include "core/ps_thumb_cache.h"
#include "ps_test_util.h"
#include "test_thumb_cache_internal.h"
#include <stdio.h>
#include <string.h>
#if PS_THUMB_SLOTS > 0
void test_decode_and_cache(void) {
    uint8_t png[2048];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view view;
    _Alignas(2) uint8_t pixels[PS_THUMB_TILE_BYTES];
    PS_CHECK(!ps_png_row_sink(NULL, NULL, 0));
    ps_thumb_cache_init(&cache);
    PS_CHECK(ps_thumb_cache_enabled(&cache));
    PS_CHECK(PS_THUMB_TILE == (PS_TIER_ID <= 2 ? 64 : (PS_TIER_ID == 3 ? 80 : 96)));
    PS_CHECK(ps_thumb_cache_capacity_bytes(&cache) == (size_t)PS_THUMB_SLOTS * PS_THUMB_TILE_BYTES);
    PS_CHECK(ps_thumb_cache_capacity_bytes(&cache) <= PS_THUMB_BUDGET_BYTES);
    PS_CHECK(sizeof(cache) <= PS_THUMB_BUDGET_BYTES);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == 0);
    PS_CHECK(ps_thumb_cache_get(&cache, "missing", &view) == false);
    PS_CHECK(read_binary("thumb_valid.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "valid", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == PS_THUMB_TILE_BYTES);
    PS_CHECK(ps_thumb_cache_get(&cache, "valid", &view));
    PS_CHECK(view.width == PS_THUMB_TILE && view.height == PS_THUMB_TILE);
    PS_CHECK(view.data_size == PS_THUMB_TILE_BYTES);
    PS_CHECK(((uintptr_t)view.data % _Alignof(uint16_t)) == 0u);
    PS_CHECK(view_rgb_at(&view, 0) == 0xF800u);
    PS_CHECK(view_rgb_at(&view, PS_THUMB_TILE - 1) == 0x001Fu);
    PS_CHECK(view_alpha_at(&view, 0) == 0xFFu);
    PS_CHECK(view_alpha_at(&view, PS_THUMB_TILE * PS_THUMB_TILE - 1) == 0xFFu);
    PS_CHECK(ps_thumb_decode_rgb565a8(&cache, png, length, pixels, PS_THUMB_TILE, PS_THUMB_TILE) ==
             PS_OK);
    PS_CHECK((uint16_t)(pixels[0] | ((uint16_t)pixels[1] << 8)) == 0xF800u);
    PS_CHECK(pixels[(size_t)PS_THUMB_TILE * PS_THUMB_TILE * 2u] == 0xFFu);
}

void test_alpha_and_rejection(void) {
    uint8_t png[4096];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view view;
    ps_thumb_cache_init(&cache);
    PS_CHECK(read_binary("thumb_alpha.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "alpha", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "alpha", &view));
    PS_CHECK(view_rgb_at(&view, 0) == 0xF800u);
    PS_CHECK(view_alpha_at(&view, 0) == 128u);
    PS_CHECK(read_binary("thumb_corrupt.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "corrupt", png, length) != PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "corrupt", &view) == false);
    PS_CHECK(read_binary("thumb_oversized.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "oversized", png, length) != PS_OK);
    PS_CHECK(read_binary("thumb_overrun.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "overrun", png, length) != PS_OK);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == PS_THUMB_TILE_BYTES);
}

void test_alpha_formats(void) {
    uint8_t raw[256];
    uint8_t png[1024];
    size_t raw_len = 0;
    size_t png_len = 0;
    size_t half = PS_THUMB_TILE / 2u;
    size_t last = PS_THUMB_TILE - 1u;
    ps_thumb_cache cache;
    ps_thumb_view view;
    ps_thumb_cache_init(&cache);
    {
        static const uint8_t ga[2 * 2 * 2] = {200, 255, 100, 0, 100, 128, 50, 255};
        PS_CHECK(make_scanlines(raw, sizeof(raw), 2, 2, 2, ga, &raw_len));
        PS_CHECK(build_png(png, sizeof(png), &png_len, 2, 2, 4, raw, raw_len, NULL, 0, NULL, 0));
        PS_CHECK(ps_thumb_cache_put_png(&cache, "ga", png, png_len) == PS_OK);
        PS_CHECK(ps_thumb_cache_get(&cache, "ga", &view));
        PS_CHECK(view_rgb_at(&view, 0) == gray565(200));
        PS_CHECK(view_alpha_at(&view, 0) == 255u);
        PS_CHECK(view_alpha_at(&view, half) == 0u);
        PS_CHECK(view_rgb_at(&view, half * PS_THUMB_TILE) == gray565(100));
        PS_CHECK(view_alpha_at(&view, half * PS_THUMB_TILE) == 128u);
        PS_CHECK(view_rgb_at(&view, last * PS_THUMB_TILE + last) == gray565(50));
        PS_CHECK(view_alpha_at(&view, last * PS_THUMB_TILE + last) == 255u);
    }
    {
        static const uint8_t rgb[2 * 2 * 3] = {255, 0, 0, 0, 0, 255, 255, 0, 0, 0, 0, 255};
        static const uint8_t trns[6] = {0, 255, 0, 0, 0, 0};
        PS_CHECK(make_scanlines(raw, sizeof(raw), 2, 2, 3, rgb, &raw_len));
        PS_CHECK(build_png(png, sizeof(png), &png_len, 2, 2, 2, raw, raw_len, NULL, 0, trns, 6));
        PS_CHECK(ps_thumb_cache_put_png(&cache, "trns-rgb", png, png_len) == PS_OK);
        PS_CHECK(ps_thumb_cache_get(&cache, "trns-rgb", &view));
        PS_CHECK(view_alpha_at(&view, 0) == 0u);
        PS_CHECK(view_rgb_at(&view, half) == 0x001Fu);
        PS_CHECK(view_alpha_at(&view, half) == 255u);
    }
    {
        static const uint8_t gray[2 * 2] = {0, 128, 0, 128};
        static const uint8_t trns[2] = {0, 0};
        PS_CHECK(make_scanlines(raw, sizeof(raw), 2, 2, 1, gray, &raw_len));
        PS_CHECK(build_png(png, sizeof(png), &png_len, 2, 2, 0, raw, raw_len, NULL, 0, trns, 2));
        PS_CHECK(ps_thumb_cache_put_png(&cache, "trns-gray", png, png_len) == PS_OK);
        PS_CHECK(ps_thumb_cache_get(&cache, "trns-gray", &view));
        PS_CHECK(view_alpha_at(&view, 0) == 0u);
        PS_CHECK(view_rgb_at(&view, half) == gray565(128));
        PS_CHECK(view_alpha_at(&view, half) == 255u);
    }
    {
        static const uint8_t indices[2 * 2] = {0, 1, 1, 0};
        static const uint8_t plte[6] = {255, 0, 0, 0, 255, 0};
        static const uint8_t trns[2] = {0, 255};
        PS_CHECK(make_scanlines(raw, sizeof(raw), 2, 2, 1, indices, &raw_len));
        PS_CHECK(build_png(png, sizeof(png), &png_len, 2, 2, 3, raw, raw_len, plte, 6, trns, 2));
        PS_CHECK(ps_thumb_cache_put_png(&cache, "indexed", png, png_len) == PS_OK);
        PS_CHECK(ps_thumb_cache_get(&cache, "indexed", &view));
        PS_CHECK(view_alpha_at(&view, 0) == 0u);
        PS_CHECK(view_rgb_at(&view, half) == 0x07E0u);
        PS_CHECK(view_alpha_at(&view, half) == 255u);
        PS_CHECK(view_alpha_at(&view, last * PS_THUMB_TILE + last) == 0u);
    }
}

void test_alpha_downscale_no_halo(void) {
    uint8_t rgba[112 * 4 * 4];
    uint8_t raw[2048];
    uint8_t png[2048];
    size_t raw_len = 0;
    size_t png_len = 0;
    ps_thumb_cache cache;
    ps_thumb_view view;
    size_t x;
    bool found = false;
    bool opaque = false;
    bool clear = false;
    for (x = 0; x < 112u; x++) {
        size_t y;
        for (y = 0; y < 4u; y++) {
            uint8_t *p = rgba + (y * 112u + x) * 4u;
            if (x < 57u) {
                p[0] = 255;
                p[1] = 0;
                p[2] = 0;
                p[3] = 255;
            } else {
                p[0] = p[1] = p[2] = p[3] = 0;
            }
        }
    }
    PS_CHECK(make_scanlines(raw, sizeof(raw), 112, 4, 4, rgba, &raw_len));
    PS_CHECK(build_png(png, sizeof(png), &png_len, 112, 4, 6, raw, raw_len, NULL, 0, NULL, 0));
    ps_thumb_cache_init(&cache);
    PS_CHECK(ps_thumb_cache_put_png(&cache, "edge", png, png_len) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "edge", &view));
    for (x = 0; x < PS_THUMB_TILE; x++) {
        uint8_t alpha = view_alpha_at(&view, x);
        if (alpha == 255u) {
            PS_CHECK(view_rgb_at(&view, x) == 0xF800u);
            opaque = true;
        } else if (alpha == 0u) {
            clear = true;
        } else {
            PS_CHECK(view_rgb_at(&view, x) == 0xF800u);
            found = true;
        }
    }
    PS_CHECK(found && opaque && clear);
}

void test_large_streaming_downscale(void) {
    ps_thumb_cache cache;
    ps_thumb_view view;
    _Alignas(2) uint8_t pixels[PS_THUMB_TILE_BYTES];
    ps_thumb_cache_init(&cache);
    PS_CHECK(ps_thumb_cache_put_png(&cache, "large-300", PNG_300, PNG_300_SIZE) == PS_OK);
    PS_CHECK(ps_thumb_cache_put_png(&cache, "large-512", PNG_512, PNG_512_SIZE) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "large-512", &view));
    PS_CHECK(view.width == PS_THUMB_TILE && view.height == PS_THUMB_TILE);
    PS_CHECK(ps_thumb_cache_get(&cache, "large-300", &view));
    PS_CHECK(view_rgb_at(&view, 0) == 0xFFFFu);
    PS_CHECK(ps_thumb_decode_rgb565a8(&cache, PNG_512, PNG_512_SIZE, pixels, PS_THUMB_TILE,
                                      PS_THUMB_TILE) == PS_OK);
    PS_CHECK((uint16_t)(pixels[0] | ((uint16_t)pixels[1] << 8)) == 0xFFFFu);
    {
        bool dark = false;
        size_t i;
        for (i = 0; i < (size_t)PS_THUMB_TILE * PS_THUMB_TILE; i++) {
            size_t offset = i * 2u;
            if ((uint16_t)(pixels[offset] | ((uint16_t)pixels[offset + 1] << 8)) == 0x0000u)
                dark = true;
        }
        PS_CHECK(dark);
    }
}

#endif
