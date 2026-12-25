/*
 * Purpose: Implements the tier-gated RGB565A8 thumbnail cache with LRU eviction.
 * Ownership: Slots live in caller storage; decode scratch is reused by the owner.
 * Threading: One UI thread serializes all decodes across caches.
 * Lifetime: Slots persist for the cache lifetime; views alias slot buffers.
 * Related: core/ps_thumb_cache.h, core/ps_png_decode.c.
 */
#include "core/ps_thumb_cache.h"

#include <stdlib.h>
#include <string.h>

#if PS_THUMB_SLOTS > 0
/* Allocate on first use. Neither the decoder nor cache views retain pointers
 * into this process-lifetime workspace after a synchronous decode. */
typedef struct decode_workspace {
    ps_png_scratch scratch;
    uint8_t pixels[PS_THUMB_TILE_BYTES];
} decode_workspace;

static decode_workspace *workspace(void) {
    static decode_workspace *buffer;
    if (buffer == NULL)
        buffer = malloc(sizeof(*buffer));
    return buffer;
}
#endif

static uint32_t next_generation(uint32_t current) {
    current++;
    return current == 0 ? 1u : current;
}

void ps_thumb_cache_init(ps_thumb_cache *cache) {
    if (cache == NULL) {
        return;
    }
#if PS_THUMB_SLOTS > 0
    {
        size_t index;
        for (index = 0; index < PS_THUMB_SLOTS; index++) {
            cache->slots[index].used = false;
            cache->slots[index].pins = 0;
            cache->slots[index].age = 0;
            cache->slots[index].key[0] = '\0';
            cache->slots[index].generation = 0;
        }
    }
#endif
    cache->used_slots = 0;
    cache->clock = 0;
    cache->generation = 1u;
}

bool ps_thumb_cache_enabled(const ps_thumb_cache *cache) {
#if PS_THUMB_SLOTS > 0
    return cache != NULL;
#else
    (void)cache;
    return false;
#endif
}

size_t ps_thumb_cache_capacity_bytes(const ps_thumb_cache *cache) {
#if PS_THUMB_SLOTS > 0
    (void)cache;
    return (size_t)PS_THUMB_SLOTS * PS_THUMB_TILE_BYTES;
#else
    (void)cache;
    return 0;
#endif
}

size_t ps_thumb_cache_used_bytes(const ps_thumb_cache *cache) {
#if PS_THUMB_SLOTS > 0
    return cache == NULL ? 0 : (size_t)cache->used_slots * PS_THUMB_TILE_BYTES;
#else
    (void)cache;
    return 0;
#endif
}

ps_err_t ps_thumb_decode_rgb565a8(ps_thumb_cache *cache, const uint8_t *png, size_t length,
                                  uint8_t *pixels, uint16_t width, uint16_t height) {
#if PS_THUMB_SLOTS > 0
    decode_workspace *work;
    ps_err_t error;
    if (cache == NULL) {
        return PS_ERR_INVALID;
    }
    work = workspace();
    if (work == NULL) {
        return PS_ERR_NOMEM;
    }
    error = ps_png_decode_rgb565a8(png, length, pixels, width, height, &work->scratch);
    return error;
#else
    (void)cache;
    (void)png;
    (void)length;
    (void)pixels;
    (void)width;
    (void)height;
    return PS_ERR_UNSUPPORTED;
#endif
}

ps_err_t ps_thumb_cache_put_png(ps_thumb_cache *cache, const char *key, const uint8_t *png,
                                size_t length) {
#if PS_THUMB_SLOTS > 0
    decode_workspace *work;
    size_t index;
    size_t free_target = PS_THUMB_SLOTS;
    size_t match = PS_THUMB_SLOTS;
    size_t target = PS_THUMB_SLOTS;
    uint64_t oldest = UINT64_MAX;
    size_t key_length;
    ps_err_t error;
    if (cache == NULL || key == NULL || key[0] == '\0') {
        return PS_ERR_INVALID;
    }
    key_length = strlen(key);
    if (key_length >= PS_THUMB_KEY_MAX) {
        return PS_ERR_INVALID;
    }
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        if (cache->slots[index].used && strcmp(cache->slots[index].key, key) == 0) {
            match = index;
            break;
        }
        if (!cache->slots[index].used && free_target == PS_THUMB_SLOTS) {
            free_target = index;
        }
    }
    if (match != PS_THUMB_SLOTS) {
        if (cache->slots[match].pins > 0) {
            return PS_ERR_BUSY;
        }
        target = match;
    } else if (free_target != PS_THUMB_SLOTS) {
        target = free_target;
    } else {
        for (index = 0; index < PS_THUMB_SLOTS; index++) {
            if (cache->slots[index].pins > 0) {
                continue;
            }
            if (cache->slots[index].age < oldest) {
                oldest = cache->slots[index].age;
                target = index;
            }
        }
    }
    if (target == PS_THUMB_SLOTS) {
        return PS_ERR_BUSY;
    }
    work = workspace();
    if (work == NULL)
        return PS_ERR_NOMEM;
    error = ps_png_decode_rgb565a8(png, length, work->pixels, PS_THUMB_TILE, PS_THUMB_TILE,
                                   &work->scratch);
    if (error != PS_OK)
        return error;
    if (!cache->slots[target].used) {
        cache->slots[target].used = true;
        cache->used_slots++;
    }
    cache->generation = next_generation(cache->generation);
    cache->slots[target].generation = cache->generation;
    memcpy(cache->pixels[target].bytes, work->pixels, PS_THUMB_TILE_BYTES);
    memcpy(cache->slots[target].key, key, key_length + 1);
    cache->slots[target].age = ++cache->clock;
    return PS_OK;
#else
    (void)cache;
    (void)key;
    (void)png;
    (void)length;
    return PS_ERR_UNSUPPORTED;
#endif
}

bool ps_thumb_cache_get(ps_thumb_cache *cache, const char *key, ps_thumb_view *view) {
#if PS_THUMB_SLOTS > 0
    size_t index;
    if (cache == NULL || key == NULL || view == NULL) {
        return false;
    }
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        ps_thumb_slot *slot = &cache->slots[index];
        if (slot->used && strcmp(slot->key, key) == 0) {
            slot->age = ++cache->clock;
            view->width = PS_THUMB_TILE;
            view->height = PS_THUMB_TILE;
            view->data = cache->pixels[index].bytes;
            view->data_size = PS_THUMB_TILE_BYTES;
            view->generation = slot->generation;
            return true;
        }
    }
    return false;
#else
    (void)cache;
    (void)key;
    (void)view;
    return false;
#endif
}

bool ps_thumb_cache_retain(ps_thumb_cache *cache, const char *key, ps_thumb_view *view) {
#if PS_THUMB_SLOTS > 0
    size_t index;
    if (cache == NULL || key == NULL || view == NULL) {
        return false;
    }
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        ps_thumb_slot *slot = &cache->slots[index];
        if (slot->used && strcmp(slot->key, key) == 0) {
            if (slot->pins == UINT16_MAX)
                return false;
            slot->age = ++cache->clock;
            slot->pins++;
            view->width = PS_THUMB_TILE;
            view->height = PS_THUMB_TILE;
            view->data = cache->pixels[index].bytes;
            view->data_size = PS_THUMB_TILE_BYTES;
            view->generation = slot->generation;
            return true;
        }
    }
    return false;
#else
    (void)cache;
    (void)key;
    (void)view;
    return false;
#endif
}

void ps_thumb_cache_release(ps_thumb_cache *cache, const ps_thumb_view *view) {
#if PS_THUMB_SLOTS > 0
    size_t index;
    if (cache == NULL || view == NULL || view->data == NULL) {
        return;
    }
    for (index = 0; index < PS_THUMB_SLOTS; index++) {
        ps_thumb_slot *slot = &cache->slots[index];
        if (slot->used && slot->generation == view->generation &&
            cache->pixels[index].bytes == view->data) {
            if (slot->pins > 0) {
                slot->pins--;
            }
            return;
        }
    }
#else
    (void)cache;
    (void)view;
#endif
}

void ps_thumb_cache_clear(ps_thumb_cache *cache) {
    if (cache == NULL) {
        return;
    }
#if PS_THUMB_SLOTS > 0
    {
        size_t index;
        for (index = 0; index < PS_THUMB_SLOTS; index++) {
            cache->slots[index].used = false;
            cache->slots[index].pins = 0;
            cache->slots[index].age = 0;
            cache->slots[index].key[0] = '\0';
            cache->slots[index].generation = 0;
        }
    }
#endif
    cache->used_slots = 0;
    cache->clock = 0;
    cache->generation = next_generation(cache->generation);
}
