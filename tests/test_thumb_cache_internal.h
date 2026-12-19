/* Internal thumbnail test fixtures and entry points. */
#ifndef TEST_THUMB_CACHE_INTERNAL_H
#define TEST_THUMB_CACHE_INTERNAL_H
#include "core/ps_thumb_cache.h"
#if PS_THUMB_SLOTS > 0
extern const uint8_t PNG_300[], PNG_512[];
extern const size_t PNG_300_SIZE, PNG_512_SIZE;
bool read_binary(const char *, uint8_t *, size_t, size_t *);
bool build_png(uint8_t *, size_t, size_t *, uint16_t, uint16_t, uint8_t, const uint8_t *, size_t,
               const uint8_t *, size_t, const uint8_t *, size_t);
bool make_scanlines(uint8_t *, size_t, uint16_t, uint16_t, size_t, const uint8_t *, size_t *);
uint16_t view_rgb_at(const ps_thumb_view *, size_t);
uint8_t view_alpha_at(const ps_thumb_view *, size_t);
uint16_t gray565(uint8_t);
void test_decode_and_cache(void);
void test_alpha_and_rejection(void);
void test_alpha_formats(void);
void test_alpha_downscale_no_halo(void);
void test_large_streaming_downscale(void);
void test_lru_access_order(void);
void test_lru_eviction(void);
void test_retain_pin_blocks_eviction(void);
void test_pin_exhaustion(void);
void test_init_and_clear_touch_metadata_only(void);
void test_release_safety(void);
#endif
#endif
