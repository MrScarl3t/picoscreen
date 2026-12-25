/* Purpose: m3_theme Material 3 foundation API.
 * Ownership: Caller owns values and LVGL parent objects.
 * Threading: LVGL operations run on the display thread.
 * Lifetime: Value types need no release. Objects follow parent lifetime.
 * Related: m3_core.h and the corresponding foundation implementation.
 */
#ifndef M3_THEME_H
#define M3_THEME_H
#include "m3_color.h"
#include "m3_dp.h"
#include "m3_motion.h"
#include <lvgl/lvgl.h>
typedef struct {
    m3_density_t density;
    m3_colors_t colors;
    m3_motion_t motion;
} m3_context_t;
void m3_theme_install(lv_display_t *display);
lv_obj_t *m3_box(lv_obj_t *parent);
#endif
