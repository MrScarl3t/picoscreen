/* Purpose: m3_ripple Material 3 foundation API.
 * Ownership: Caller owns values and LVGL parent objects.
 * Threading: LVGL operations run on the display thread.
 * Lifetime: Value types need no release. Objects follow parent lifetime.
 * Related: m3_core.h and the corresponding foundation implementation.
 */
#ifndef M3_RIPPLE_H
#define M3_RIPPLE_H
#include "m3_dp.h"
#include <lvgl/lvgl.h>
typedef struct {
    lv_obj_t *dot;
    uint32_t started, released;
    bool active, lifting;
} m3_ripple_t;

/* Focus geometry: 3 dp ring with a 2 dp outward gap outside the state layer. */
enum { M3_FOCUS_RING_DP = 3, M3_FOCUS_GAP_DP = 2, M3_STATE_LAYER_DP = 40 };

void m3_ripple_init(m3_ripple_t *ripple, lv_obj_t *clip);
void m3_ripple_press(m3_ripple_t *ripple, uint32_t now);
void m3_ripple_release(m3_ripple_t *ripple, uint32_t now);
bool m3_ripple_tick(m3_ripple_t *ripple, uint32_t now, lv_color_t color, bool reduced);
/* Draw the 3 dp outward focus ring in the supplied secondary role color. */
void m3_focus_ring(lv_obj_t *obj, m3_density_t density, lv_color_t color, bool focused);
#endif
