#include <stdio.h>
#include <string.h>

#include "core/ps_thumb_cache.h"
#include "ps_test_util.h"
#include "test_thumb_cache_internal.h"

#if PS_THUMB_SLOTS > 0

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
    test_alpha_formats();
    test_alpha_downscale_no_halo();
    test_large_streaming_downscale();
    test_lru_access_order();
    test_lru_eviction();
    test_retain_pin_blocks_eviction();
    test_pin_exhaustion();
    test_init_and_clear_touch_metadata_only();
    test_release_safety();
#else
    test_disabled();
#endif
    return ps_test_report("thumb_cache");
}
