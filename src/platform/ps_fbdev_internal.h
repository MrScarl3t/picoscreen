/*
 * Purpose: Shares framebuffer rotation and logical size helpers.
 * Ownership: Mutates only the supplied framebuffer descriptor.
 * Threading: Single framebuffer owner thread.
 * Lifetime: No allocation; updates descriptor dimensions in place.
 * Related: platform/ps_fbdev.c, platform/ps_fbdev_surface.c.
 */
#ifndef PS_FBDEV_INTERNAL_H
#define PS_FBDEV_INTERNAL_H

#include "platform/ps_fbdev.h"

static inline bool rotation_valid(int32_t rotation) {
    return rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270;
}

static inline void set_logical_size(ps_fbdev *fb) {
    if (fb->rotation == 90 || fb->rotation == 270) {
        fb->width = fb->phys_h;
        fb->height = fb->phys_w;
    } else {
        fb->width = fb->phys_w;
        fb->height = fb->phys_h;
    }
}

#endif /* PS_FBDEV_INTERNAL_H */
