/*
 * Purpose: minimal dependency-free RGB565-to-PNG writer (stored deflate blocks).
 * Ownership: caller owns the path and pixel buffer; writer holds no state.
 * Threading: no globals; separate files may be written concurrently.
 * Allocation/lifetime: temporary raw/compressed buffers are freed before return.
 * Related: sim/ps_sim_display.c, sim/picoscreen_sim.c
 */
#ifndef PS_UI_PNG_H
#define PS_UI_PNG_H

#include <stdint.h>

int ps_ui_png_write_rgb565(const char *path, const uint16_t *pixels, int32_t width, int32_t height);

#endif /* PS_UI_PNG_H */
