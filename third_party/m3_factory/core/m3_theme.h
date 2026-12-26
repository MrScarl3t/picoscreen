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
/* Clear any LVGL display theme and set the active screen base font to Roboto 14.
 * Always leaves display->theme NULL; a NULL display targets the LVGL default
 * display, matching lv_display_set_theme(). */
void m3_theme_install(lv_display_t *display);

/* Install the M3 base screen font without clearing or replacing the display
 * theme. Leaves display->theme unchanged whether NULL or non-NULL, and sets
 * the active screen base text font to Roboto 14 as with m3_theme_install().
 * NULL display is ignored. */
void m3_theme_install_preserve(lv_display_t *display);
lv_obj_t *m3_box(lv_obj_t *parent);
#endif
