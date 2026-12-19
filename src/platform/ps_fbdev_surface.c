/*
 * Purpose: Manages logical surface rotation, memory-backed surfaces and clearing.
 * Ownership: Mutates caller's framebuffer; memory surfaces own their allocation.
 * Threading: Single framebuffer owner thread.
 * Lifetime: Memory surface ends at ps_fbdev_close; no persistent shared state.
 * Related: platform/ps_fbdev.c, platform/ps_fbdev_internal.h.
 */
#include "platform/ps_fbdev_internal.h"

#include <stdlib.h>
#include <string.h>

uint32_t ps_fbdev_alpha_bits(const ps_fbdev *fb) {
    uint32_t mask;
    if (fb == NULL || fb->bpp != 32 || fb->a_len == 0 || fb->a_off >= 32 || fb->a_len > 32 ||
        (uint32_t)fb->a_off + (uint32_t)fb->a_len > 32) {
        return 0;
    }
    mask = fb->a_len >= 32 ? UINT32_MAX : ((1u << fb->a_len) - 1u);
    return mask << fb->a_off;
}

bool ps_fbdev_set_rotation(ps_fbdev *fb, int32_t rotation) {
    if (fb == NULL || !rotation_valid(rotation)) {
        return false;
    }
    fb->rotation = rotation;
    set_logical_size(fb);
    return true;
}

ps_err_t ps_fbdev_open_memory_ex(ps_fbdev *fb, int32_t width, int32_t height, uint8_t bpp,
                                 int32_t rotation) {
    size_t bytes_per_pixel;
    size_t stride;
    size_t bytes;
    if (fb == NULL || width <= 0 || height <= 0 || (bpp != 16 && bpp != 32) ||
        !rotation_valid(rotation)) {
        return PS_ERR_INVALID;
    }
    bytes_per_pixel = bpp / 8u;
    if (bytes_per_pixel < 1u || bytes_per_pixel > 4u ||
        (size_t)width > SIZE_MAX / bytes_per_pixel) {
        return PS_ERR_TOO_LARGE;
    }
    stride = (size_t)width * bytes_per_pixel;
    if (stride > (size_t)INT32_MAX || (size_t)height > SIZE_MAX / stride) {
        return PS_ERR_TOO_LARGE;
    }
    bytes = stride * (size_t)height;
    if (bytes == 0) {
        return PS_ERR_INVALID;
    }
    memset(fb, 0, sizeof(*fb));
    fb->fd = -1;
    fb->mem = calloc(1, bytes);
    if (fb->mem == NULL) {
        return PS_ERR_NOMEM;
    }
    fb->mem_size = bytes;
    fb->mem_owned = true;
    fb->phys_w = width;
    fb->phys_h = height;
    fb->stride = (int32_t)stride;
    fb->bpp = bpp;
    fb->rotation = rotation;
    fb->width = width;
    fb->height = height;
    if (bpp == 16) {
        fb->r_off = 11;
        fb->r_len = 5;
        fb->g_off = 5;
        fb->g_len = 6;
        fb->b_off = 0;
        fb->b_len = 5;
    } else {
        fb->r_off = 16;
        fb->r_len = 8;
        fb->g_off = 8;
        fb->g_len = 8;
        fb->b_off = 0;
        fb->b_len = 8;
    }
    set_logical_size(fb);
    return PS_OK;
}

ps_err_t ps_fbdev_open_memory(ps_fbdev *fb, int32_t width, int32_t height) {
    return ps_fbdev_open_memory_ex(fb, width, height, 16, 0);
}

static void clear_buf(uint8_t *buf, const ps_fbdev *fb) {
    size_t total;
    uint32_t alpha;
    int32_t x, y;
    if (buf == NULL || fb->stride <= 0 || fb->phys_w <= 0 || fb->phys_h <= 0) {
        return;
    }
    total = (size_t)fb->stride * (size_t)fb->phys_h;
    memset(buf, 0, total);
    alpha = ps_fbdev_alpha_bits(fb);
    if (alpha == 0) {
        return;
    }
    for (y = 0; y < fb->phys_h; y++) {
        uint8_t *row = buf + (size_t)y * (size_t)fb->stride;
        for (x = 0; x < fb->phys_w; x++) {
            memcpy(row + (size_t)x * 4u, &alpha, sizeof(alpha));
        }
    }
}

void ps_fbdev_clear(ps_fbdev *fb) {
    if (fb == NULL) {
        return;
    }
    if (fb->pwrite_mode) {
        size_t row_bytes;
        uint32_t alpha;
        int32_t x, y;
        if (fb->row_buf == NULL || fb->fd < 0 || fb->phys_w <= 0 || fb->phys_h <= 0) {
            if (ps_fbdev_fallback_mmap(fb)) {
                clear_buf(fb->mem, fb);
            }
            return;
        }
        row_bytes = (size_t)fb->phys_w * 4u;
        memset(fb->row_buf, 0, row_bytes);
        alpha = ps_fbdev_alpha_bits(fb);
        if (alpha != 0) {
            for (x = 0; x < fb->phys_w; x++) {
                memcpy(fb->row_buf + (size_t)x * 4u, &alpha, sizeof(alpha));
            }
        }
        for (y = 0; y < fb->phys_h; y++) {
            if (!ps_fbdev_pwrite_row(fb, y, 0, fb->row_buf, row_bytes)) {
                if (ps_fbdev_fallback_mmap(fb)) {
                    clear_buf(fb->mem, fb);
                }
                return;
            }
        }
        return;
    }
    clear_buf(fb->mem, fb);
}
