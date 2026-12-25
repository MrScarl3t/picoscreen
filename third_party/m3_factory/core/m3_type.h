/* Purpose: m3_type Material 3 foundation API.
 * Ownership: Caller owns values and LVGL parent objects.
 * Threading: LVGL operations run on the display thread.
 * Lifetime: Value types need no release. Objects follow parent lifetime.
 * Related: m3_core.h and the corresponding foundation implementation.
 */
#ifndef M3_TYPE_H
#define M3_TYPE_H
#include "m3_dp.h"
#include <lvgl/lvgl.h>
typedef enum {
    M3_DISPLAY_LARGE,
    M3_DISPLAY_MEDIUM,
    M3_DISPLAY_SMALL,
    M3_HEADLINE_LARGE,
    M3_HEADLINE_MEDIUM,
    M3_HEADLINE_SMALL,
    M3_TITLE_LARGE,
    M3_TITLE_MEDIUM,
    M3_TITLE_SMALL,
    M3_BODY_LARGE,
    M3_BODY_MEDIUM,
    M3_BODY_SMALL,
    M3_LABEL_LARGE,
    M3_LABEL_MEDIUM,
    M3_LABEL_SMALL,
    M3_TYPE_COUNT
} m3_type_role_t;
typedef struct {
    float size, line_height, tracking;
    uint16_t weight;
} m3_type_t;
m3_type_t m3_type(m3_type_role_t role, bool emphasized);
void m3_type_apply(lv_obj_t *label, m3_density_t density, m3_type_role_t role, bool emphasized);
#endif
