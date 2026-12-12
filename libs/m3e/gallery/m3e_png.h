/*
 * Purpose: minimal dependency-free PNG writer for RGB565 framebuffers.
 * Ownership: caller owns the path and pixel buffer; writer holds no state.
 * Thread/reentrancy: no globals; separate files may be written concurrently.
 * Allocation/lifetime: temporary scanline buffers are freed before returning.
 * Related: m3e_dump.c, gallery/CMakeLists.txt.
 */
#ifndef M3E_PNG_H
#define M3E_PNG_H

#include <stdint.h>

int m3e_png_write_rgb565(const char *path, const uint16_t *pixels, int32_t width, int32_t height);

#endif /* M3E_PNG_H */
