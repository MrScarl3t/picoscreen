/*
 * Purpose: Declares the bounded tier-gated RGB565A8 thumbnail LRU cache.
 * Ownership: Caller owns cache storage; views point into cache-owned slots.
 * Threading: Single UI owner across caches; decodes share lazy process-lifetime scratch.
 * Lifetime: Views stay valid until evicted or cleared; retain pins a slot
 *            against eviction and clear invalidates outstanding view generations.
 * Related: core/ps_png_decode.h, core/ps_files.h, ui/ps_ui_util.c.
 */
#ifndef PS_THUMB_CACHE_H
#define PS_THUMB_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_budget.h"
#include "core/ps_err.h"
#include "core/ps_png_decode.h"

#define PS_THUMB_KEY_MAX 160
#define PS_THUMB_TILE_BYTES (PS_THUMB_TILE * PS_THUMB_TILE * 3u)

#if PS_TIER_ID <= 1
#define PS_THUMB_SLOTS 0u
#define PS_THUMB_BUDGET_BYTES 0u
#elif PS_TIER_ID == 2
#define PS_THUMB_SLOTS 12u
#define PS_THUMB_BUDGET_BYTES (200u * 1024u)
#elif PS_TIER_ID == 3
#define PS_THUMB_SLOTS 12u
#define PS_THUMB_BUDGET_BYTES (240u * 1024u)
#elif PS_TIER_ID == 4
#define PS_THUMB_SLOTS 31u
#define PS_THUMB_BUDGET_BYTES (1024u * 1024u)
#else
#define PS_THUMB_SLOTS 64u
#define PS_THUMB_BUDGET_BYTES (2048u * 1024u)
#endif

typedef struct ps_thumb_view {
    uint16_t width;
    uint16_t height;
    const uint8_t *data;
    size_t data_size;
    uint32_t generation;
} ps_thumb_view;

#if PS_THUMB_SLOTS > 0
/* RGB565 plane followed by an alpha plane in one contiguous aligned buffer. */
typedef union ps_thumb_pixels {
    uint16_t rgb[PS_THUMB_TILE * PS_THUMB_TILE];
    uint8_t bytes[PS_THUMB_TILE_BYTES];
} ps_thumb_pixels;
_Static_assert(sizeof(ps_thumb_pixels) == PS_THUMB_TILE_BYTES,
               "thumbnail pixel storage must be contiguous with no tail padding");

typedef struct ps_thumb_slot {
    char key[PS_THUMB_KEY_MAX];
    uint64_t age;
    uint16_t pins;
    bool used;
    uint32_t generation;
} ps_thumb_slot;
#endif

/*
 * Decode scratch is shared across caches and allocated on first use.
 * A pinned replacement or a fully pinned cache returns PS_ERR_BUSY.
 */
typedef struct ps_thumb_cache {
    uint64_t clock;
    uint32_t generation;
    uint16_t used_slots;
#if PS_THUMB_SLOTS > 0
    ps_thumb_slot slots[PS_THUMB_SLOTS];
    ps_thumb_pixels pixels[PS_THUMB_SLOTS];
#endif
} ps_thumb_cache;

#if PS_THUMB_SLOTS > 0
_Static_assert(sizeof(ps_thumb_cache) <= PS_THUMB_BUDGET_BYTES,
               "thumbnail cache exceeds its tier memory budget");
#endif

void ps_thumb_cache_init(ps_thumb_cache *cache);
bool ps_thumb_cache_enabled(const ps_thumb_cache *cache);
size_t ps_thumb_cache_capacity_bytes(const ps_thumb_cache *cache);
size_t ps_thumb_cache_used_bytes(const ps_thumb_cache *cache);
ps_err_t ps_thumb_cache_put_png(ps_thumb_cache *cache, const char *key, const uint8_t *png,
                                size_t length);
bool ps_thumb_cache_get(ps_thumb_cache *cache, const char *key, ps_thumb_view *view);
/* Non-pinning lookup plus pin increment and LRU age touch. */
bool ps_thumb_cache_retain(ps_thumb_cache *cache, const char *key, ps_thumb_view *view);
/* Decrement pin count for the slot matching view->data and generation; safe no-op otherwise. */
void ps_thumb_cache_release(ps_thumb_cache *cache, const ps_thumb_view *view);
void ps_thumb_cache_clear(ps_thumb_cache *cache);
ps_err_t ps_thumb_decode_rgb565a8(ps_thumb_cache *cache, const uint8_t *png, size_t length,
                                  uint8_t *pixels, uint16_t width, uint16_t height);

#endif /* PS_THUMB_CACHE_H */
