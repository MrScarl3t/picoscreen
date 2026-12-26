/*
 * Purpose: Renders cached RGB565A8 thumbnails as frameless LVGL images with a fallback.
 * Ownership: Widgets alias cache slot memory pinned via retain until image deletion.
 * Threading: Single UI thread only.
 * Lifetime: Zero pixel copy; retained cache slot is released in LV_EVENT_DELETE.
 * Related: ui/ps_ui_util.h, core/ps_thumb_cache.c
 */
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ps_thumb_cache s_thumbs;
static bool s_thumbs_ready;

void ps_ui_job_thumb_key(char *key, size_t capacity, const char *host, uint16_t port,
                         const char *filename) {
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)host; *p; p++)
        hash = (hash ^ *p) * 16777619u;
    hash = (hash ^ port) * 16777619u;
    snprintf(key, capacity, "job-%08x-%s", (unsigned)hash, filename);
}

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

static void thumb_image_dispose(ps_thumb_image *image) {
    if (!image)
        return;
    ps_thumb_cache_release(image->cache, &image->view);
    free(image);
}

static void thumb_image_apply_scale(lv_obj_t *img, const ps_thumb_image *image, int32_t width,
                                    int32_t height) {
    uint32_t scale_w;
    uint32_t scale_h;
    if (!img || !image || width <= 0 || height <= 0 || image->view.width == 0 ||
        image->view.height == 0)
        return;
    scale_w = (uint32_t)(((int64_t)width * 256) / image->view.width);
    scale_h = (uint32_t)(((int64_t)height * 256) / image->view.height);
    uint32_t scale = scale_w < scale_h ? scale_w : scale_h;
    lv_image_set_scale(img, scale ? scale : 1);
}

static void thumb_image_size(lv_event_t *e) {
    lv_obj_t *img = lv_event_get_target(e);
    ps_thumb_image *image = lv_event_get_user_data(e);
    if (!img || !image)
        return;
    thumb_image_apply_scale(img, image, lv_obj_get_content_width(img),
                            lv_obj_get_content_height(img));
}

static ps_thumb_image *thumb_image_new(const char *key) {
    ps_thumb_cache *cache;
    ps_thumb_image *image;
    if (key == NULL || key[0] == '\0')
        return NULL;
    cache = ps_ui_thumb_cache();
    /* Widget metadata only: pixel data stays aliased in the pinned cache slot. */
    image = malloc(sizeof(*image));
    if (image == NULL)
        return NULL;
    memset(image, 0, sizeof(*image));
    image->cache = cache;
    if (!ps_thumb_cache_retain(cache, key, &image->view)) {
        free(image);
        return NULL;
    }
    image->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    image->dsc.header.cf = LV_COLOR_FORMAT_RGB565A8;
    image->dsc.header.w = image->view.width;
    image->dsc.header.h = image->view.height;
    image->dsc.header.stride = (uint32_t)image->view.width * 2u;
    image->dsc.data_size = (uint32_t)image->view.data_size;
    image->dsc.data = image->view.data;
    return image;
}

/* Consumes image on success (released via delete callback) and on failure. */
static lv_obj_t *thumb_image_wrap(lv_obj_t *parent, ps_thumb_image *image, int32_t width,
                                  int32_t height) {
    lv_obj_t *wrap;
    lv_obj_t *obj;
    int32_t init_w;
    int32_t init_h;
    wrap = lv_obj_create(parent);
    if (wrap == NULL) {
        thumb_image_dispose(image);
        return NULL;
    }
    lv_obj_set_size(wrap, width > 0 ? width : LV_PCT(100), height > 0 ? height : LV_PCT(100));
    lv_obj_set_scrollable(wrap, false);
    lv_obj_set_clickable(wrap, false);
    lv_obj_set_event_bubble(wrap, true);
    ps_ui_pad(wrap, 0, 0, 0);
    /* A light tonal scrim keeps dark transparent previews readable on dark cards. */
    ps_ui_m3_style_apply_bg(wrap, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);

    obj = lv_image_create(wrap);
    if (obj == NULL) {
        lv_obj_delete(wrap);
        thumb_image_dispose(image);
        return NULL;
    }
    ps_ui_transparent(obj);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_event_bubble(obj, true);
    if (lv_obj_add_event_cb(obj, thumb_image_delete, LV_EVENT_DELETE, image) == NULL) {
        lv_obj_delete(wrap);
        thumb_image_dispose(image);
        return NULL;
    }
    lv_image_set_src(obj, &image->dsc);
    lv_obj_set_size(obj, LV_PCT(100), LV_PCT(100));
    /* Preserve the gcode aspect ratio: letterbox instead of stretching. */
    lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_CONTAIN);
    init_w = width > 0 ? width : lv_obj_get_content_width(wrap);
    init_h = height > 0 ? height : lv_obj_get_content_height(wrap);
    thumb_image_apply_scale(obj, image, init_w, init_h);
    lv_obj_add_event_cb(obj, thumb_image_size, LV_EVENT_SIZE_CHANGED, image);
    return wrap;
}

static lv_obj_t *thumb_fallback_fixed(lv_obj_t *parent, int32_t size) {
    lv_obj_t *cube = ps_ui_cube(parent, size);
    if (cube) {
        lv_obj_set_clickable(cube, false);
        lv_obj_set_event_bubble(cube, true);
    }
    return cube;
}

static void thumb_cube_resize(lv_event_t *e) {
    lv_obj_t *wrap = lv_event_get_target(e);
    lv_obj_t *cube;
    int32_t w;
    int32_t h;
    int32_t side;
    if (!wrap)
        return;
    cube = lv_obj_get_child(wrap, 0);
    if (!cube)
        return;
    w = lv_obj_get_content_width(wrap);
    h = lv_obj_get_content_height(wrap);
    side = w < h ? w : h;
    if (side < 1)
        return;
    lv_obj_set_size(cube, side, side);
    lv_obj_align(cube, LV_ALIGN_CENTER, 0, 0);
}

static lv_obj_t *thumb_fallback_box(lv_obj_t *parent, int32_t width, int32_t height) {
    lv_obj_t *wrap;
    lv_obj_t *cube;
    int32_t side;
    wrap = lv_obj_create(parent);
    if (wrap == NULL)
        return NULL;
    lv_obj_set_size(wrap, width > 0 ? width : LV_PCT(100), height > 0 ? height : LV_PCT(100));
    lv_obj_set_scrollable(wrap, false);
    lv_obj_set_clickable(wrap, false);
    lv_obj_set_event_bubble(wrap, true);
    ps_ui_pad(wrap, 0, 0, 0);
    /* Keep fallback previews legible on dark cards as well as light cards. */
    ps_ui_m3_style_apply_bg(wrap, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
    side = (width > 0 && height > 0) ? (width < height ? width : height) : 1;
    if (side < 1)
        side = 1;
    cube = ps_ui_cube(wrap, side);
    if (cube == NULL) {
        lv_obj_delete(wrap);
        return NULL;
    }
    lv_obj_set_clickable(cube, false);
    lv_obj_set_event_bubble(cube, true);
    lv_obj_align(cube, LV_ALIGN_CENTER, 0, 0);
    if (width <= 0 || height <= 0)
        lv_obj_add_event_cb(wrap, thumb_cube_resize, LV_EVENT_SIZE_CHANGED, NULL);
    return wrap;
}

lv_obj_t *ps_ui_thumb(lv_obj_t *parent, const char *key, int32_t size) {
    ps_thumb_image *image;
    lv_obj_t *wrap;
    if (!parent || size <= 0)
        return NULL;
    image = thumb_image_new(key);
    if (image == NULL)
        return thumb_fallback_fixed(parent, size);
    wrap = thumb_image_wrap(parent, image, size, size);
    if (wrap == NULL)
        return thumb_fallback_fixed(parent, size);
    return wrap;
}

lv_obj_t *ps_ui_thumb_image_box(lv_obj_t *parent, const char *key, int32_t width, int32_t height) {
    if (!parent)
        return NULL;
    ps_thumb_image *image = thumb_image_new(key);
    return image ? thumb_image_wrap(parent, image, width, height) : NULL;
}

lv_obj_t *ps_ui_thumb_box(lv_obj_t *parent, const char *key, int32_t width, int32_t height) {
    if (!parent)
        return NULL;
    lv_obj_t *wrap = ps_ui_thumb_image_box(parent, key, width, height);
    return wrap ? wrap : thumb_fallback_box(parent, width, height);
}
