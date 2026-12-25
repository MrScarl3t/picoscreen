#include "core/ps_thumb_cache.h"
#include "ps_test_util.h"
#include "test_thumb_cache_internal.h"
#include <stdio.h>
#include <string.h>
#if PS_THUMB_SLOTS > 0
void test_lru_access_order(void) {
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

void test_lru_eviction(void) {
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

void test_retain_pin_blocks_eviction(void) {
    uint8_t png[2048];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view pinned;
    ps_thumb_view view;
    char key[24];
    size_t index;
    PS_CHECK(read_binary("thumb_valid.png", png, sizeof(png), &length));
    ps_thumb_cache_init(&cache);
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_put_png(&cache, key, png, length) == PS_OK);
    }
    PS_CHECK(ps_thumb_cache_retain(&cache, "tile-0", &pinned));
    for (index = 1; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_get(&cache, key, &view));
    }
    PS_CHECK(ps_thumb_cache_put_png(&cache, "extra", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-0", &view));
    PS_CHECK(view.data == pinned.data);
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-1", &view) == false);
    ps_thumb_cache_release(&cache, &pinned);
    for (index = 2; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_get(&cache, key, &view));
    }
    PS_CHECK(ps_thumb_cache_get(&cache, "extra", &view));
    PS_CHECK(ps_thumb_cache_put_png(&cache, "extra2", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-0", &view) == false);
    PS_CHECK(ps_thumb_cache_get(&cache, "extra", &view));
    PS_CHECK(ps_thumb_cache_get(&cache, "extra2", &view));
}

void test_pin_exhaustion(void) {
    uint8_t png[2048];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view pinned[PS_THUMB_SLOTS];
    ps_thumb_view view;
    char key[24];
    size_t index;
    PS_CHECK(read_binary("thumb_valid.png", png, sizeof(png), &length));
    ps_thumb_cache_init(&cache);
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_put_png(&cache, key, png, length) == PS_OK);
    }
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_retain(&cache, key, &pinned[index]));
    }
    PS_CHECK(ps_thumb_cache_put_png(&cache, "overflow", png, length) == PS_ERR_BUSY);
    PS_CHECK(ps_thumb_cache_put_png(&cache, "tile-0", png, 1) == PS_ERR_BUSY);
    PS_CHECK(ps_thumb_cache_used_bytes(&cache) == ps_thumb_cache_capacity_bytes(&cache));
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_get(&cache, key, &view));
    }
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        ps_thumb_cache_release(&cache, &pinned[index]);
    }
    PS_CHECK(ps_thumb_cache_put_png(&cache, "overflow", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "overflow", &view));
}

void test_init_and_clear_touch_metadata_only(void) {
    ps_thumb_cache cache;
    size_t index;
    cache.pixels[0].bytes[0] = 0x5Au;
    memset(cache.slots, 0xA5, sizeof(cache.slots));
    cache.clock = 99;
    cache.used_slots = PS_THUMB_SLOTS;
    ps_thumb_cache_init(&cache);
    PS_CHECK(cache.clock == 0);
    PS_CHECK(cache.used_slots == 0);
    PS_CHECK(cache.pixels[0].bytes[0] == 0x5Au);
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        PS_CHECK(!cache.slots[index].used);
        PS_CHECK(cache.slots[index].pins == 0);
        PS_CHECK(cache.slots[index].age == 0);
        PS_CHECK(cache.slots[index].key[0] == '\0');
    }
    cache.slots[0].used = true;
    cache.slots[0].pins = 7;
    cache.slots[0].age = 42;
    cache.slots[0].key[0] = 'k';
    cache.used_slots = 1;
    cache.clock = 5;
    ps_thumb_cache_clear(&cache);
    PS_CHECK(cache.clock == 0);
    PS_CHECK(cache.used_slots == 0);
    PS_CHECK(cache.pixels[0].bytes[0] == 0x5Au);
    PS_CHECK(!cache.slots[0].used);
    PS_CHECK(cache.slots[0].pins == 0);
    PS_CHECK(cache.slots[0].age == 0);
    PS_CHECK(cache.slots[0].key[0] == '\0');
}

void test_release_safety(void) {
    uint8_t png[2048];
    size_t length = 0;
    ps_thumb_cache cache;
    ps_thumb_view view;
    ps_thumb_view bogus;
    char key[24];
    size_t index;
    PS_CHECK(read_binary("thumb_valid.png", png, sizeof(png), &length));
    ps_thumb_cache_init(&cache);
    PS_CHECK(ps_thumb_cache_put_png(&cache, "tile-0", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_retain(&cache, "tile-0", &view));
    ps_thumb_cache_release(NULL, &view);
    ps_thumb_cache_release(&cache, NULL);
    memset(&bogus, 0, sizeof(bogus));
    ps_thumb_cache_release(&cache, &bogus);
    bogus.data = view.data + 1;
    ps_thumb_cache_release(&cache, &bogus);
    ps_thumb_cache_release(&cache, &view);
    ps_thumb_cache_release(&cache, &view);
    for (index = 1; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_put_png(&cache, key, png, length) == PS_OK);
    }
    for (index = 1; index < PS_THUMB_SLOTS; index++) {
        snprintf(key, sizeof(key), "tile-%zu", index);
        PS_CHECK(ps_thumb_cache_get(&cache, key, &view));
    }
    PS_CHECK(ps_thumb_cache_put_png(&cache, "extra", png, length) == PS_OK);
    PS_CHECK(ps_thumb_cache_get(&cache, "tile-0", &view) == false);
    {
        ps_thumb_cache reused;
        ps_thumb_view old_view;
        ps_thumb_view live_view;
        ps_thumb_cache_init(&reused);
        PS_CHECK(ps_thumb_cache_put_png(&reused, "old", png, length) == PS_OK);
        PS_CHECK(ps_thumb_cache_retain(&reused, "old", &old_view));
        ps_thumb_cache_clear(&reused);
        PS_CHECK(ps_thumb_cache_put_png(&reused, "new", png, length) == PS_OK);
        PS_CHECK(ps_thumb_cache_retain(&reused, "new", &live_view));
        PS_CHECK(live_view.data == old_view.data);
        ps_thumb_cache_release(&reused, &old_view);
        PS_CHECK(ps_thumb_cache_put_png(&reused, "new", png, length) == PS_ERR_BUSY);
        ps_thumb_cache_release(&reused, &live_view);
        PS_CHECK(ps_thumb_cache_put_png(&reused, "new", png, length) == PS_OK);
    }
}

#endif
