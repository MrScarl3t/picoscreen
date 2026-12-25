/*
 * Purpose: first-party HSL tonal palette generator and sRGB contrast helpers.
 * Ownership: pure C11 helpers; callers own the output role table.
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

typedef struct {
    double hue;    /* 0..360, rounded seed hue */
    double chroma; /* 0..1 tonal chroma scale (fades neutral seeds out) */
} ps_ui_palette_seed_t;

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
void ps_ui_palette_seed(uint32_t seed_rgb, ps_ui_palette_seed_t *out);
uint32_t ps_ui_palette_hue_tone(double hue, double sat, double light, double chroma);
uint32_t ps_ui_palette_tone(const ps_ui_palette_seed_t *seed, double sat, double light);
void ps_ui_palette_build(uint32_t seed_rgb, bool dark, uint32_t out[PS_UI_PALETTE_ROLE_COUNT]);

#ifdef __cplusplus
}
#endif

#endif /* PS_UI_PALETTE_H */
