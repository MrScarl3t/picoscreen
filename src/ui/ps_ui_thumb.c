/*
 * Purpose: Renders cached RGB565A8 thumbnails as frameless LVGL images with a fallback.
 * Ownership: Pixel copies use libc malloc and are freed with the LVGL image tree.
 * Threading: Single UI thread only.
 * Lifetime: One lazily initialised cache for the process lifetime; image data per widget.
 * Related: ui/ps_ui_util.h, core/ps_thumb_cache.c
 */
#include "ui/ps_ui_util.h"

#include <stdlib.h>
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
    uint8_t *pixels;
    lv_obj_t *obj;
} ps_thumb_image;

static void thumb_image_delete(lv_event_t *e) {
    ps_thumb_image *image = lv_event_get_user_data(e);
    if (image) {
        free(image->pixels);
        free(image);
    }
}

static lv_obj_t *thumb_fallback(lv_obj_t *parent, int32_t size) {
    return ps_ui_cube(parent, size);
}

lv_obj_t *ps_ui_thumb(lv_obj_t *parent, const char *key, int32_t size) {
    ps_thumb_view view;
    ps_thumb_cache *cache;
    ps_thumb_image *image;
    size_t bytes;
    uint8_t *pixels;
    lv_obj_t *wrap;
    lv_obj_t *obj;
    uint32_t scale_w;
    uint32_t scale_h;
    if (!parent || size <= 0) {
        return NULL;
    }

    cache = ps_ui_thumb_cache();
    if (key == NULL || key[0] == '\0' || !ps_thumb_cache_get(cache, key, &view)) {
        return thumb_fallback(parent, size);
    }

    bytes = view.data_size;
    /* Keep full per-widget pixel copies off LVGL's small builtin heap. */
    image = malloc(sizeof(*image));
    pixels = malloc(bytes);
    if (image == NULL || pixels == NULL) {
        free(pixels);
        free(image);
        return thumb_fallback(parent, size);
    }
    memset(image, 0, sizeof(*image));
    memcpy(pixels, view.data, bytes);
    image->pixels = pixels;
    image->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    image->dsc.header.cf = LV_COLOR_FORMAT_RGB565A8;
    image->dsc.header.w = view.width;
    image->dsc.header.h = view.height;
    image->dsc.header.stride = (uint32_t)view.width * 2u;
    image->dsc.data_size = (uint32_t)bytes;
    image->dsc.data = pixels;

    /* Transparent frameless wrapper: the alpha image floats on the card surface. */
    wrap = lv_obj_create(parent);
    if (wrap == NULL) {
        free(pixels);
        free(image);
        return thumb_fallback(parent, size);
    }
    lv_obj_set_size(wrap, size, size);
    lv_obj_set_scrollable(wrap, false);
    ps_ui_pad(wrap, 0, 0, 0);
    ps_ui_transparent(wrap);

    obj = lv_image_create(wrap);
    if (obj == NULL) {
        lv_obj_delete(wrap);
        free(pixels);
        free(image);
        return thumb_fallback(parent, size);
    }
    ps_ui_transparent(obj);
    lv_image_set_src(obj, &image->dsc);
    scale_w = (uint32_t)(((int64_t)size * 256) / view.width);
    scale_h = (uint32_t)(((int64_t)size * 256) / view.height);
    lv_image_set_scale(obj, scale_w < scale_h ? scale_w : scale_h);
    lv_obj_set_size(obj, size, size);
    /* Preserve the gcode aspect ratio: letterbox instead of stretching. */
    lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_add_event_cb(obj, thumb_image_delete, LV_EVENT_DELETE, image);
    return wrap;
}
