/* Purpose: m3_dp Material 3 foundation API.
 * Ownership: Caller owns values and LVGL parent objects.
 * Threading: LVGL operations run on the display thread.
 * Lifetime: Value types need no release. Objects follow parent lifetime.
 * Related: m3_core.h and the corresponding foundation implementation.
 */
#ifndef M3_DP_H
#define M3_DP_H
#include <lvgl/lvgl.h>
typedef struct {
    float dpi;
    float font_scale;
} m3_density_t;
typedef enum { M3_COMPACT, M3_MEDIUM, M3_EXPANDED } m3_window_t;
int32_t m3_dp(m3_density_t density, float dp);
int32_t m3_sp(m3_density_t density, float sp);
m3_window_t m3_window_class(m3_density_t density, int32_t width);
#endif
