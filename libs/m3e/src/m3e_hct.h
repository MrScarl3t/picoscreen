/*
 * Purpose: HCT (CAM16 hue/chroma + CIE L* tone) seed extraction and tone solver.
 * Ownership: private to libs/m3e; no shared mutable output beyond a cached view.
 * Thread/reentrancy: pure after a one-time viewing-condition init; single UI thread.
 * Allocation/lifetime: no allocation.
 * Related: m3e_color.c, m3e_tokens.c
 */
#ifndef M3E_HCT_H
#define M3E_HCT_H

#include <stdint.h>

/* CAM16 hue (degrees) and chroma of the seed colour. */
void m3e__hct_seed(uint32_t seed_rgb, double *hue_deg, double *chroma);

/* sRGB 0xRRGGBB for CAM16 (hue, chroma) at CIE L* tone, gamut-mapped. */
uint32_t m3e__hct_from(double tone, double chroma, double hue_deg);

#endif /* M3E_HCT_H */
