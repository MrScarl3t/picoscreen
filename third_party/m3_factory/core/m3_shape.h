/* Purpose: m3_shape Material 3 foundation API.
 * Ownership: Caller owns values and LVGL parent objects.
 * Threading: LVGL operations run on the display thread.
 * Lifetime: Value types need no release. Objects follow parent lifetime.
 * Related: m3_core.h and the corresponding foundation implementation.
 */
#ifndef M3_SHAPE_H
#define M3_SHAPE_H
#include "m3_dp.h"
#include <lvgl/lvgl.h>
typedef enum {
    M3_CORNER_NONE,
    M3_CORNER_4,
    M3_CORNER_8,
    M3_CORNER_12,
    M3_CORNER_16,
    M3_CORNER_20,
    M3_CORNER_28,
    M3_CORNER_32,
    M3_CORNER_48,
    M3_CORNER_FULL
} m3_corner_t;
enum { M3_SHAPE_COUNT = 7, M3_SHAPE_POINTS = 48 };
float m3_corner_dp(m3_corner_t corner, float short_edge_dp);
float m3_lerp(float a, float b, float t);
void m3_shape_morph(lv_point_precise_t out[M3_SHAPE_POINTS], unsigned from, unsigned to,
                    float amount, float radius);
#endif
