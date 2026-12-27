/* Purpose: Generate sRGB tonal palettes in Material HCT using CAM16 and CIE L*.
 * Ownership: Caller owns all input and output values.
 * Threading: Pure color calculations can run on any thread.
 * Lifetime: Value types need no initialization or release.
 * Related: m3_color.h provides theme role colors.
 */
#ifndef M3_DYNAMIC_COLOR_HCT_H
#define M3_DYNAMIC_COLOR_HCT_H

#include <lvgl/lvgl.h>

typedef struct {
    double hue;
    double chroma;
} m3_hct_palette_t;

/* Preserve the seed's CAM16 hue in degrees and its CAM16 chroma. */
m3_hct_palette_t m3_hct_palette_from_seed(lv_color_t seed);

/* Wrap finite hue and clamp CIE L* tone to [0, 100]. Nonfinite tone yields black.
 * Nonfinite hue or chroma, or nonpositive chroma, yields a neutral gray.
 * Out-of-gamut requests use the sRGB boundary at the requested hue and tone.
 */
lv_color_t m3_hct_palette_tone(m3_hct_palette_t palette, double tone);

#endif
