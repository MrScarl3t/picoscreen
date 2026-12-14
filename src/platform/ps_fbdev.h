/*
 * Purpose: Owns Linux framebuffer discovery, mmap, rotation, and RGB565 output.
 * Ownership: The caller owns ps_fbdev storage; the module owns fd, mapping, and buffer.
 * Threading: Single-owner; not synchronized. Present must run on the render thread.
 * Lifetime: ps_fbdev_open maps until ps_fbdev_close; dummy buffers are heap owned.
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
    char path[PS_FBDEV_PATH_MAX];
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
    int32_t rotation;
    int32_t width;
    int32_t height;
} ps_fbdev;

/* Finds the lowest usable /dev/fbN; returns path or NULL. */
const char *ps_fbdev_discover(char *path, size_t capacity);
/* Opens a real framebuffer; NULL path auto-discovers. Rotation is 0/90/180/270. */
ps_err_t ps_fbdev_open(ps_fbdev *fb, const char *path, int32_t rotation);
/* Blanks or unblanks the panel; false on dummy surfaces or when both paths fail. */
bool ps_fbdev_set_blank(ps_fbdev *fb, bool blanked);
/* Updates logical rotation live; accepts 0/90/180/270, swapping width/height. */
bool ps_fbdev_set_rotation(ps_fbdev *fb, int32_t rotation);
/* Allocates an in-memory RGB565 surface that follows the same flush path. */
ps_err_t ps_fbdev_open_memory(ps_fbdev *fb, int32_t width, int32_t height);
/* Test/simulator variant with explicit depth (16bpp RGB565 / 32bpp XRGB8888) and rotation. */
ps_err_t ps_fbdev_open_memory_ex(ps_fbdev *fb, int32_t width, int32_t height, uint8_t bpp,
                                 int32_t rotation);
/* Presents an RGB565 logical rect, converting and rotating into the panel. */
void ps_fbdev_present(ps_fbdev *fb, int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                      const uint16_t *pixels, int32_t pixel_stride);
void ps_fbdev_clear(ps_fbdev *fb);
/* Unmaps and closes; safe on a zeroed struct. */
void ps_fbdev_close(ps_fbdev *fb);

#endif /* PS_FBDEV_H */
