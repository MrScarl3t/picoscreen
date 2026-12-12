/*
 * Purpose: internal sRGB/XYZ conversions, WCAG contrast and blending helpers.
 * Ownership: private to libs/m3e; not installed.
 * Thread/reentrancy: pure functions, no shared state.
 * Allocation/lifetime: no allocation.
 * Related: m3e_hct.c, m3e_tokens.c, m3e_viz_mesh.c
 */
#ifndef M3E_COLOR_H
#define M3E_COLOR_H

#include <stdbool.h>
#include <stdint.h>

#define M3E_PI 3.14159265358979323846

uint32_t m3e__rgb_u32(uint8_t r, uint8_t g, uint8_t b);
void m3e__rgb_split(uint32_t rgb, uint8_t *r, uint8_t *g, uint8_t *b);

/* sRGB (0xRRGGBB) -> CIE XYZ with Y in [0,1]. */
void m3e__srgb_to_xyz01(uint32_t rgb, double xyz[3]);

/* CIE XYZ (Y in [0,1]) -> linear sRGB clamped to [0,1]. Returns false if out of gamut. */
bool m3e__xyz01_to_linear(const double xyz[3], double rgb[3]);

/* Linear sRGB [0,1] -> gamma-encoded sRGB [0,1]. */
double m3e__linear_to_srgb(double c);

double m3e__luminance(uint32_t rgb);
double m3e__contrast(uint32_t fg, uint32_t bg);
uint32_t m3e__best_on(uint32_t bg);
uint32_t m3e__ensure_contrast(uint32_t fg, uint32_t bg, double target);
uint32_t m3e__blend(uint32_t a, uint32_t b, double t);

#endif /* M3E_COLOR_H */
