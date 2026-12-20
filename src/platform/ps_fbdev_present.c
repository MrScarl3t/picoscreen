/*
 * Purpose: Blits LVGL RGB565 regions into the framebuffer by mmap or pwrite rows.
 * Ownership: Writes caller's fbdev mapping/fd plus its reusable row buffer only.
 * Threading: Render thread only; called from the LVGL flush callback.
 * Lifetime: No allocation; pwrite mode may lazily mmap via ps_fbdev_fallback_mmap.
 * Related: platform/ps_fbdev.h, platform/ps_fbdev.c.
 */
#include "platform/ps_fbdev.h"

#include <string.h>

static uint32_t expand_channel(uint32_t value, uint32_t length) {
    if (length == 0) {
        return 0;
    }
    if (length >= 8) {
        return value << (length - 8);
    }
    return value >> (8 - length);
}

static uint8_t s_r5[32];
static uint8_t s_g6[64];
static bool s_lut_ready;

static void build_lut(void) {
    uint32_t i;
    for (i = 0; i < 32u; i++)
        s_r5[i] = (uint8_t)((i * 255u + 15u) / 31u);
    for (i = 0; i < 64u; i++)
        s_g6[i] = (uint8_t)((i * 255u + 31u) / 63u);
    s_lut_ready = true;
}

typedef struct {
    uint32_t alpha;
    uint32_t red[32];
    uint32_t green[64];
    uint32_t blue[32];
    bool rgb8888;
} rgb_conversion;

static void build_conversion(const ps_fbdev *fb, rgb_conversion *conversion) {
    conversion->alpha = ps_fbdev_alpha_bits(fb);
    conversion->rgb8888 = fb->rotation == 0 && fb->r_off == 16 && fb->g_off == 8 &&
                          fb->b_off == 0 && fb->r_len == 8 && fb->g_len == 8 && fb->b_len == 8;
    if (conversion->rgb8888)
        return;
    for (size_t i = 0; i < 32; i++) {
        conversion->red[i] = expand_channel(s_r5[i], fb->r_len) << fb->r_off;
        conversion->blue[i] = expand_channel(s_r5[i], fb->b_len) << fb->b_off;
    }
    for (size_t i = 0; i < 64; i++)
        conversion->green[i] = expand_channel(s_g6[i], fb->g_len) << fb->g_off;
}

static uint32_t compose_rgb(const rgb_conversion *conversion, uint16_t color) {
    return conversion->alpha | conversion->red[color >> 11] |
           conversion->green[(color >> 5) & 0x3Fu] | conversion->blue[color & 0x1Fu];
}

static void convert_row(const rgb_conversion *conversion, uint8_t *row, const uint16_t *source,
                        size_t count) {
    if (conversion->rgb8888) {
        uint32_t alpha = conversion->alpha;
        for (size_t i = 0; i < count; i++) {
            uint16_t color = source[i];
            uint32_t value = alpha | (uint32_t)s_r5[color >> 11] << 16 |
                             (uint32_t)s_g6[(color >> 5) & 0x3Fu] << 8 | s_r5[color & 0x1Fu];
            memcpy(row + i * 4u, &value, sizeof(value));
        }
    } else {
        for (size_t i = 0; i < count; i++) {
            uint32_t value = compose_rgb(conversion, source[i]);
            memcpy(row + i * 4u, &value, sizeof(value));
        }
    }
}

static void put_pixel(ps_fbdev *fb, const rgb_conversion *conversion, int32_t x, int32_t y,
                      uint16_t color) {
    uint8_t *row = fb->mem + (size_t)y * (size_t)fb->stride;
    if (fb->bpp == 16) {
        uint16_t value = color;
        if (fb->swap_rb) {
            value = (uint16_t)(((color & 0x001Fu) << 11) | (color & 0x07E0u) |
                               ((color & 0xF800u) >> 11));
        }
        memcpy(row + (size_t)x * 2u, &value, sizeof(value));
    } else {
        uint32_t value = compose_rgb(conversion, color);
        memcpy(row + (size_t)x * 4u, &value, sizeof(value));
    }
}

static void map_point(const ps_fbdev *fb, int32_t lx, int32_t ly, int32_t *px, int32_t *py) {
    switch (fb->rotation) {
    case 90:
        *px = fb->height - 1 - ly;
        *py = lx;
        break;
    case 180:
        *px = fb->width - 1 - lx;
        *py = fb->height - 1 - ly;
        break;
    case 270:
        *px = ly;
        *py = fb->width - 1 - lx;
        break;
    default:
        *px = lx;
        *py = ly;
        break;
    }
}

static bool present_rot0_32_pwrite(ps_fbdev *fb, const rgb_conversion *conversion, int32_t x1,
                                   int32_t y1, int32_t x2, int32_t y2, const uint16_t *pixels,
                                   int32_t pixel_stride, int32_t origin_x, int32_t origin_y) {
    int32_t y;
    if (fb->row_buf == NULL) {
        return false;
    }
    for (y = y1; y <= y2; y++) {
        const uint16_t *source =
            pixels + (size_t)(y - origin_y) * (size_t)pixel_stride + (size_t)(x1 - origin_x);
        size_t count = (size_t)(x2 - x1 + 1);
        convert_row(conversion, fb->row_buf, source, count);
        if (!ps_fbdev_pwrite_row(fb, y, x1, fb->row_buf, count * 4u)) {
            return false;
        }
    }
    return true;
}

bool ps_fbdev_present(ps_fbdev *fb, int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                      const uint16_t *pixels, int32_t pixel_stride) {
    int32_t origin_x, origin_y, x, y;
    if (fb == NULL || (fb->mem == NULL && !fb->pwrite_mode) || pixels == NULL ||
        pixel_stride <= 0) {
        return false;
    }
    if (fb->pwrite_mode && (fb->rotation != 0 || fb->bpp != 32)) {
        if (!ps_fbdev_fallback_mmap(fb)) {
            return false;
        }
    }
    origin_x = x1;
    origin_y = y1;
    if (x1 < 0) {
        x1 = 0;
    }
    if (y1 < 0) {
        y1 = 0;
    }
    if (x2 >= fb->width) {
        x2 = fb->width - 1;
    }
    if (y2 >= fb->height) {
        y2 = fb->height - 1;
    }
    if (x1 > x2 || y1 > y2) {
        return false;
    }
    if (fb->rotation == 0 && fb->bpp == 16 && !fb->swap_rb) {
        for (y = y1; y <= y2; y++) {
            const uint16_t *source =
                pixels + (size_t)(y - origin_y) * (size_t)pixel_stride + (size_t)(x1 - origin_x);
            memcpy(fb->mem + (size_t)y * (size_t)fb->stride + (size_t)x1 * 2u, source,
                   (size_t)(x2 - x1 + 1) * sizeof(uint16_t));
        }
        return true;
    }
    rgb_conversion conversion;
    if (fb->bpp != 16) {
        if (!s_lut_ready)
            build_lut();
        build_conversion(fb, &conversion);
    }
    if (fb->rotation == 0 && fb->bpp == 32) {
        /* Unrotated 32 bpp panel: no per-pixel mapping or bounds checks needed. */
        if (fb->pwrite_mode) {
            if (present_rot0_32_pwrite(fb, &conversion, x1, y1, x2, y2, pixels, pixel_stride,
                                       origin_x, origin_y)) {
                return true;
            }
            if (!ps_fbdev_fallback_mmap(fb)) {
                return false;
            }
        }
        if (fb->mem != NULL) {
            for (y = y1; y <= y2; y++) {
                const uint16_t *source = pixels + (size_t)(y - origin_y) * (size_t)pixel_stride +
                                         (size_t)(x1 - origin_x);
                uint8_t *row = fb->mem + (size_t)y * (size_t)fb->stride + (size_t)x1 * 4u;
                convert_row(&conversion, row, source, (size_t)(x2 - x1 + 1));
            }
        }
        return fb->mem != NULL;
    }
    for (y = y1; y <= y2; y++) {
        const uint16_t *source =
            pixels + (size_t)(y - origin_y) * (size_t)pixel_stride + (size_t)(x1 - origin_x);
        for (x = x1; x <= x2; x++) {
            int32_t px, py;
            map_point(fb, x, y, &px, &py);
            if (px < 0 || py < 0 || px >= fb->phys_w || py >= fb->phys_h) {
                continue;
            }
            put_pixel(fb, &conversion, px, py, source[x - x1]);
        }
    }
    return true;
}
