/*
 * Purpose: sRGB conversion, blending, contrast, and HSL color-picker conversion.
 * Ownership: pure C11 helpers; callers own all input and output values.
 * Thread/reentrancy: pure functions, no shared mutable state.
 * Allocation/lifetime: no allocation and no globals.
 * Related: core/ps_ui_palette.c, ui/ps_ui_m3.c.
 */
#ifndef PS_UI_PALETTE_H
#define PS_UI_PALETTE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PS_UI_PALETTE_DEFAULT_SEED 0x3B82F6u

typedef enum {
    PS_UI_PALETTE_ROLE_PRIMARY = 0,
    PS_UI_PALETTE_ROLE_ON_PRIMARY,
    PS_UI_PALETTE_ROLE_PRIMARY_CONTAINER,
    PS_UI_PALETTE_ROLE_ON_PRIMARY_CONTAINER,
    PS_UI_PALETTE_ROLE_SECONDARY,
    PS_UI_PALETTE_ROLE_ON_SECONDARY,
    PS_UI_PALETTE_ROLE_SECONDARY_CONTAINER,
    PS_UI_PALETTE_ROLE_ON_SECONDARY_CONTAINER,
    PS_UI_PALETTE_ROLE_TERTIARY,
    PS_UI_PALETTE_ROLE_ON_TERTIARY,
    PS_UI_PALETTE_ROLE_TERTIARY_CONTAINER,
    PS_UI_PALETTE_ROLE_ON_TERTIARY_CONTAINER,
    PS_UI_PALETTE_ROLE_SURFACE,
    PS_UI_PALETTE_ROLE_SURFACE_LOW,
    PS_UI_PALETTE_ROLE_SURFACE_CONTAINER,
    PS_UI_PALETTE_ROLE_SURFACE_CONTAINER_HIGH,
    PS_UI_PALETTE_ROLE_ON_SURFACE,
    PS_UI_PALETTE_ROLE_ON_SURFACE_VARIANT,
    PS_UI_PALETTE_ROLE_OUTLINE,
    PS_UI_PALETTE_ROLE_OUTLINE_VARIANT,
    PS_UI_PALETTE_ROLE_ERROR,
    PS_UI_PALETTE_ROLE_ON_ERROR,
    PS_UI_PALETTE_ROLE_ERROR_CONTAINER,
    PS_UI_PALETTE_ROLE_ON_ERROR_CONTAINER,
    PS_UI_PALETTE_ROLE_WARNING,
    PS_UI_PALETTE_ROLE_ON_WARNING,
    PS_UI_PALETTE_ROLE_SUCCESS,
    PS_UI_PALETTE_ROLE_ON_SUCCESS,
    PS_UI_PALETTE_ROLE_SHADOW,
    PS_UI_PALETTE_ROLE_SCRIM,
    PS_UI_PALETTE_ROLE_COUNT
} ps_ui_palette_role_t;

uint32_t ps_ui_color_rgb_u32(uint8_t r, uint8_t g, uint8_t b);
void ps_ui_color_rgb_split(uint32_t rgb, uint8_t *r, uint8_t *g, uint8_t *b);
void ps_ui_color_srgb_to_xyz01(uint32_t rgb, double xyz[3]);
bool ps_ui_color_xyz01_to_linear(const double xyz[3], double rgb[3]);
double ps_ui_color_linear_to_srgb(double c);
double ps_ui_color_luminance(uint32_t rgb);
double ps_ui_color_contrast(uint32_t fg, uint32_t bg);
uint32_t ps_ui_color_best_on(uint32_t bg);
uint32_t ps_ui_color_ensure_contrast(uint32_t fg, uint32_t bg, double target);
uint32_t ps_ui_color_blend(uint32_t a, uint32_t b, double t);

uint32_t ps_ui_palette_hsl_to_rgb(double hue_deg, double sat_pct, double light_pct);

#ifdef __cplusplus
}
#endif

#endif /* PS_UI_PALETTE_H */
