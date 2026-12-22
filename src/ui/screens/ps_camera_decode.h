/*
 * Purpose: Decodes bounded camera snapshots into LVGL preview tiles.
 * Ownership: Caller owns snapshot bytes, pixel storage, and descriptor.
 * Threading: Reentrant with independent caller buffers.
 * Lifetime: Descriptor aliases the caller's pixel storage after success.
 * Related: ps_camera_fetch.c, core/ps_png_decode.h, LVGL TJpgDec.
 */
#ifndef PS_CAMERA_DECODE_H
#define PS_CAMERA_DECODE_H

#include "core/ps_err.h"
#include "lvgl.h"

#define PS_CAMERA_TILE 96u

/* pixels holds PS_CAMERA_TILE * PS_CAMERA_TILE * 3 bytes, aligned for RGB565. */
ps_err_t ps_camera_decode(const uint8_t *body, size_t length, uint16_t *pixels,
                          lv_image_dsc_t *image);

#endif
