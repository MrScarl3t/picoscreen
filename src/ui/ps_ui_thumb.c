/*
 * Purpose: Renders cached RGB565 thumbnails as LVGL images with a monochrome fallback.
 * Ownership: Images and their pixel copies belong to the LVGL tree and are freed on delete.
 * Threading: Single UI thread only.
 * Lifetime: One lazily initialised cache for the process lifetime; image data per widget.
 * Related: ui/ps_ui_util.h, core/ps_thumb_cache.c
 */
#include "ui/ps_ui_util.h"

#include <string.h>

static ps_thumb_cache s_thumbs;
static bool s_thumbs_ready;

ps_thumb_cache *ps_ui_thumb_cache(void) {
    if (!s_thumbs_ready) {
        ps_thumb_cache_init(&s_thumbs);
        s_thumbs_ready = true;
    }
    return &s_thumbs;
}

typedef struct ps_thumb_image {
    lv_image_dsc_t dsc;
    uint16_t *pixels;
    lv_obj_t *obj;
} ps_thumb_image;

static void thumb_image_delete(lv_event_t *e) {
    ps_thumb_image *image = lv_event_get_user_data(e);
    if (image) {
        lv_free(image->pixels);
        lv_free(image);
    }
}

lv_obj_t *ps_ui_thumb(lv_obj_t *parent, const char *key, int32_t size) {
    ps_thumb_view view;
    ps_thumb_cache *cache = ps_ui_thumb_cache();
    if (key && key[0] != '\0' && ps_thumb_cache_get(cache, key, &view)) {
        ps_thumb_image *image = lv_malloc(sizeof(*image));
        size_t bytes = (size_t)view.width * view.height * sizeof(uint16_t);
        uint16_t *pixels = lv_malloc(bytes);
        if (image && pixels) {
            memset(image, 0, sizeof(*image));
            memcpy(pixels, view.pixels, bytes);
            image->pixels = pixels;
            image->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
            image->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
            image->dsc.header.w = view.width;
            image->dsc.header.h = view.height;
            image->dsc.header.stride = (uint32_t)view.width * 2u;
            image->dsc.data_size = (uint32_t)bytes;
            image->dsc.data = (const uint8_t *)pixels;
            image->obj = lv_image_create(parent);
            if (image->obj) {
                lv_image_set_src(image->obj, &image->dsc);
                lv_image_set_scale(image->obj, (uint32_t)((size * 256) / PS_THUMB_TILE));
                lv_obj_set_size(image->obj, size, size);
                lv_obj_add_event_cb(image->obj, thumb_image_delete, LV_EVENT_DELETE, image);
                return image->obj;
            }
        }
        lv_free(pixels);
        lv_free(image);
    }
    lv_obj_t *fallback =
        ps_ui_label(parent, LV_SYMBOL_FILE, M3E_TEXT_HEADLINE, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_size(fallback, size, size);
    ps_ui_text_center(fallback);
    return fallback;
}
