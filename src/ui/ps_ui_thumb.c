/*
 * Purpose: Renders cached RGB565A8 thumbnails as frameless LVGL images with a fallback.
 * Ownership: Widgets alias cache slot memory pinned via retain until image deletion.
 * Threading: Single UI thread only.
 * Lifetime: Zero pixel copy; retained cache slot is released in LV_EVENT_DELETE.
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
    ps_thumb_cache *cache;
    ps_thumb_view view;
} ps_thumb_image;

static void thumb_image_delete(lv_event_t *e) {
    ps_thumb_image *image = lv_event_get_user_data(e);
    if (image) {
        ps_thumb_cache_release(image->cache, &image->view);
        free(image);
    }
}

static lv_obj_t *thumb_fallback(lv_obj_t *parent, int32_t size) {
    return ps_ui_cube(parent, size);
}

lv_obj_t *ps_ui_thumb(lv_obj_t *parent, const char *key, int32_t size) {
    ps_thumb_cache *cache;
    ps_thumb_image *image;
    lv_obj_t *wrap;
    lv_obj_t *obj;
    uint32_t scale_w;
    uint32_t scale_h;
    if (!parent || size <= 0) {
        return NULL;
    }

    cache = ps_ui_thumb_cache();
    if (key == NULL || key[0] == '\0') {
        return thumb_fallback(parent, size);
    }

    /* Widget metadata only: pixel data stays aliased in the pinned cache slot. */
    image = malloc(sizeof(*image));
    if (image == NULL) {
        return thumb_fallback(parent, size);
    }
    memset(image, 0, sizeof(*image));
    image->cache = cache;
    if (!ps_thumb_cache_retain(cache, key, &image->view)) {
        free(image);
        return thumb_fallback(parent, size);
    }
    image->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    image->dsc.header.cf = LV_COLOR_FORMAT_RGB565A8;
    image->dsc.header.w = image->view.width;
    image->dsc.header.h = image->view.height;
    image->dsc.header.stride = (uint32_t)image->view.width * 2u;
    image->dsc.data_size = (uint32_t)image->view.data_size;
    image->dsc.data = image->view.data;

    /* Transparent frameless wrapper: the alpha image floats on the card surface. */
    wrap = lv_obj_create(parent);
    if (wrap == NULL) {
        ps_thumb_cache_release(image->cache, &image->view);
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
        ps_thumb_cache_release(image->cache, &image->view);
        free(image);
        return thumb_fallback(parent, size);
    }
    ps_ui_transparent(obj);
    lv_image_set_src(obj, &image->dsc);
    scale_w = (uint32_t)(((int64_t)size * 256) / image->view.width);
    scale_h = (uint32_t)(((int64_t)size * 256) / image->view.height);
    lv_image_set_scale(obj, scale_w < scale_h ? scale_w : scale_h);
    lv_obj_set_size(obj, size, size);
    /* Preserve the gcode aspect ratio: letterbox instead of stretching. */
    lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_add_event_cb(obj, thumb_image_delete, LV_EVENT_DELETE, image);
    return wrap;
}
