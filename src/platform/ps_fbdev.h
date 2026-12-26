/*
 * Purpose: Owns Linux framebuffer discovery, pwrite/mmap output, rotation, and RGB565 blits.
 * Ownership: Caller owns ps_fbdev; module owns fd, optional mapping, row buffer, memory surface.
 * Threading: Single-owner; not synchronized. Present must run on the render thread.
 * Lifetime: pwrite mode lazily falls back to mmap; all resources release in ps_fbdev_close.
 * Related: platform/ps_evdev.h, app/ps_app.c, core/ps_err.h.
 */
#ifndef PS_FBDEV_H
#define PS_FBDEV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_FBDEV_PATH_MAX 64

typedef struct ps_fbdev {
    int fd;
    uint8_t *mem;
    size_t mem_size;
    bool mem_owned;
    bool blanked;
    bool blank_ioctl_unsupported;
    char path[PS_FBDEV_PATH_MAX];
    int32_t reported_diagonal_tenths; /* 0 when physical dimensions are unavailable */
    int32_t phys_w;
    int32_t phys_h;
    int32_t stride;
    uint8_t bpp;
    bool swap_rb;
    uint8_t r_off;
    uint8_t r_len;
    uint8_t g_off;
    uint8_t g_len;
    uint8_t b_off;
    uint8_t b_len;
    uint8_t a_off;
    uint8_t a_len;
    int32_t rotation;
    int32_t width;
    int32_t height;
    /* Unrotated real 32bpp fbdev uses pwrite rows instead of a resident mapping.
     * Rotated jzfb panels (Creality K1 Max, rotation 90) have Rss 0 mappings and keep mmap. */
    bool pwrite_mode;
    uint8_t *row_buf;
    size_t smem_len;
} ps_fbdev;

/* Finds the lowest usable /dev/fbN; returns path or NULL. */
const char *ps_fbdev_discover(char *path, size_t capacity);
/* Opens a real framebuffer; NULL path auto-discovers. Rotation is 0/90/180/270. */
ps_err_t ps_fbdev_open(ps_fbdev *fb, const char *path, int32_t rotation);
/* Blanks or unblanks the panel; false on dummy surfaces or when both paths fail. */
bool ps_fbdev_set_blank(ps_fbdev *fb, bool blanked);
/* Updates logical rotation live; accepts 0/90/180/270, swapping width/height. */
bool ps_fbdev_set_rotation(ps_fbdev *fb, int32_t rotation);
/* Returns the 32bpp alpha field bitmask, or 0 when no valid alpha field exists. */
uint32_t ps_fbdev_alpha_bits(const ps_fbdev *fb);
/* Allocates an in-memory RGB565 surface that follows the same flush path. */
ps_err_t ps_fbdev_open_memory(ps_fbdev *fb, int32_t width, int32_t height);
/* Test/simulator variant with explicit depth (16bpp RGB565 / 32bpp XRGB8888) and rotation. */
ps_err_t ps_fbdev_open_memory_ex(ps_fbdev *fb, int32_t width, int32_t height, uint8_t bpp,
                                 int32_t rotation);
/* Presents an RGB565 logical rect; returns true when the write succeeds. */
bool ps_fbdev_present(ps_fbdev *fb, int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                      const uint16_t *pixels, int32_t pixel_stride);
void ps_fbdev_clear(ps_fbdev *fb);
/* Unmaps and closes; safe on a zeroed struct (fd <= 0 is never closed). */
void ps_fbdev_close(ps_fbdev *fb);
/* Internal: lazily mmap the framebuffer and drop pwrite state; true if mapped. */
bool ps_fbdev_fallback_mmap(ps_fbdev *fb);
/* Internal: pwrite one 32bpp row segment at (y * stride + x * 4). */
bool ps_fbdev_pwrite_row(ps_fbdev *fb, int32_t y, int32_t x, const uint8_t *data, size_t bytes);

#endif /* PS_FBDEV_H */
