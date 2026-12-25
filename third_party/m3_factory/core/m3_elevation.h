/* Purpose: Material 3 elevation shadows and clipping prevention helpers.
 * Ownership: Caller owns the LVGL object and passes its theme shadow color.
 * Threading: Apply on the LVGL display thread only.
 * Lifetime: Styles live with the object; no owned storage is allocated.
 * Related: m3_theme.h, m3_core.h and templates using elevated surfaces.
 */
#ifndef M3_ELEVATION_H
#define M3_ELEVATION_H

#include "m3_dp.h"
#include <lvgl/lvgl.h>

typedef enum {
    M3_ELEVATION_0 = 0,
    M3_ELEVATION_1 = 1,
    M3_ELEVATION_2 = 2,
    M3_ELEVATION_3 = 3,
    M3_ELEVATION_6 = 6
} m3_elevation_t;

/* Returns the shadow width in dp for a supported elevation level. */
int32_t m3_elevation_dp(m3_elevation_t elevation);

/* Apply a non-clipped M3 shadow: 1/2/3/6 dp levels, transparent at 0 or disabled. */
void m3_elevation_apply(lv_obj_t *obj, m3_density_t density, lv_color_t shadow_color,
                        m3_elevation_t elevation, bool disabled);

/* Apply an explicit shadow width/offset, or clear it when disabled/width <= 0. */
void m3_elevation_apply_dp(lv_obj_t *obj, m3_density_t density, lv_color_t shadow_color,
                           float width_dp, float offset_dp, bool disabled);

#endif
