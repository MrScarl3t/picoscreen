/* Purpose: Roboto 400 and 500 bitmap font selection for Material 3 type tokens.
 * Ownership: Core library owns immutable font data.
 * Threading: Font pointers are read-only and safe on the LVGL display thread.
 * Lifetime: Returned fonts have static lifetime.
 * Related: m3_type.h, m3_theme.h and m3_core.h.
 */
#ifndef M3_ROBOTO_FONTS_H
#define M3_ROBOTO_FONTS_H

#include <lvgl/lvgl.h>

/* Optional font size groups; defaults preserve all 30 baked fonts. */
#ifndef M3_ROBOTO_ENABLE_LARGE
#define M3_ROBOTO_ENABLE_LARGE 1
#endif
#ifndef M3_ROBOTO_ENABLE_MED_LARGE
#define M3_ROBOTO_ENABLE_MED_LARGE 1
#endif

const lv_font_t *m3_roboto_font_nearest(int32_t target_px, uint16_t weight);

#endif
