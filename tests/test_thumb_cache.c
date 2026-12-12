#include <stdio.h>
#include <string.h>

#include "core/ps_thumb_cache.h"
#include "ps_test_util.h"

static bool read_binary(const char *name, uint8_t *buffer, size_t capacity, size_t *length) {
    return ps_fixture_read(name, (char *)buffer, capacity, length);
}

#if PS_THUMB_SLOTS > 0

static void test_decode_and_cache(void) {
    uint8_t png[2048];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view view;
    uint16_t pixels[PS_THUMB_TILE * PS_THUMB_TILE];
    ps_thumb_cache_init(&cache);
    PS_CHECK(ps_thumb_cache_enabled(&cache));
    PS_CHECK(ps_thumb_cache_capacity_bytes(&cache) == (size_t)PS_THUMB_SLOTS * PS_THUMB_TILE_BYTES);
    PS_CHECK(sizeof(cache) <= PS_THUMB_BUDGET_BYTES);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == 0);
    PS_CHECK(ps_thumb_cache_get(&cache, "missing", &view) == false);
    PS_CHECK(read_binary("thumb_valid.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "valid", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == PS_THUMB_TILE_BYTES);
    PS_CHECK(ps_thumb_cache_get(&cache, "valid", &view));
    PS_CHECK(view.width == PS_THUMB_TILE && view.height == PS_THUMB_TILE);
    PS_CHECK(view.pixels[0] == 0xF800u);
    PS_CHECK(view.pixels[PS_THUMB_TILE - 1] == 0x001Fu);
    PS_CHECK(ps_thumb_decode_rgb565(&cache, png, length, pixels, PS_THUMB_TILE, PS_THUMB_TILE) ==
             PS_OK);
    PS_CHECK(pixels[0] == 0xF800u);
}

static void test_alpha_and_rejection(void) {
    uint8_t png[4096];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view view;
    ps_thumb_cache_init(&cache);
    PS_CHECK(read_binary("thumb_alpha.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "alpha", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "alpha", &view));
    PS_CHECK((view.pixels[0] & 0xF800u) == 0x8000u);
    PS_CHECK(read_binary("thumb_corrupt.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "corrupt", png, length) != PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "corrupt", &view) == false);
    PS_CHECK(read_binary("thumb_oversized.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "oversized", png, length) != PS_OK);
    PS_CHECK(read_binary("thumb_overrun.png", png, sizeof(png), &length));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "overrun", png, length) != PS_OK);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == PS_THUMB_TILE_BYTES);
}

static void test_lru_access_order(void) {
    uint8_t png[2048];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view view;
    char key[24];
    size_t index;
    PS_CHECK(read_binary("thumb_valid.png", png, sizeof(png), &length));
    ps_thumb_cache_init(&cache);
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_put_png(&cache, key, png, length) == PS_OK);
    }
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-0", &view));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "extra", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-0", &view));
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-1", &view) == false);
}

static void test_lru_eviction(void) {
    uint8_t png[2048];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view view;
    char key[24];
    size_t index;
    PS_CHECK(read_binary("thumb_valid.png", png, sizeof(png), &length));
    ps_thumb_cache_init(&cache);
    for (index = 0; index < PS_THUMB_SLOTS + 8u; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_put_png(&cache, key, png, length) == PS_OK);
        PS_CHECK(ps_thumb_cache_used_bytes(&cache) <= ps_thumb_cache_capacity_bytes(&cache));
    }
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == ps_thumb_cache_capacity_bytes(&cache));
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-0", &view) == false);
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-7", &view) == false);
    snprintf(key, sizeof(key), "tile-%zu", (size_t)(PS_THUMB_SLOTS + 7u));
    PS_CHECK(ps_thumb_cache_get(&cache, key, &view));
    ps_thumb_cache_clear(&cache);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == 0);
    PS_CHECK(ps_thumb_cache_get(&cache, key, &view) == false);
}

#else

static void test_disabled(void) {
    uint8_t png[16] = {0};
    ps_thumb_cache cache;
    ps_thumb_view view;
    ps_thumb_cache_init(&cache);
    PS_CHECK(ps_thumb_cache_enabled(&cache) == false);
    PS_CHECK(ps_thumb_cache_capacity_bytes(&cache) == 0);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == 0);
    PS_CHECK(ps_thumb_cache_put_png(&cache, "k", png, sizeof(png)) == PS_ERR_UNSUPPORTED);
    PS_CHECK(ps_thumb_cache_get(&cache, "k", &view) == false);
}

#endif

int main(void) {
#if PS_THUMB_SLOTS > 0
    test_decode_and_cache();
    test_alpha_and_rejection();
    test_lru_access_order();
    test_lru_eviction();
#else
    test_disabled();
#endif
    return ps_test_report("thumb_cache");
}
