/*
 * Purpose: reference HSL tonal palette generator (seed -> M3 Expressive role colours).
 * Ownership: private to libs/m3e; callers copy the returned role table.
 * Thread/reentrancy: pure functions, no shared mutable state.
 * Allocation/lifetime: no allocation; the caller owns the output array.
 * Related: m3e_tokens.c, m3e_color.c.
 */
#ifndef M3E_PALETTE_H
#define M3E_PALETTE_H

#include <stdbool.h>
#include <stdint.h>

#include "m3e/m3e_tokens.h"

typedef struct {
    double hue;    /* 0..360, rounded seed hue */
    double chroma; /* 0..1 tonal chroma scale (fades neutral seeds out) */
} m3e_palette_seed_t;

void m3e__palette_seed(uint32_t seed_rgb, m3e_palette_seed_t *out);

/* HSL at a fixed hue; sat is a percentage multiplied by the seed chroma. */
uint32_t m3e__palette_hue_tone(double hue, double sat, double light, double chroma);

/* HSL tone on the seed hue. */
uint32_t m3e__palette_tone(const m3e_palette_seed_t *seed, double sat, double light);

/* Fills out[M3E_ROLE_COUNT] with the dark or light reference palette. */
void m3e__palette_build(uint32_t seed_rgb, bool dark, uint32_t out[M3E_ROLE_COUNT]);

#endif /* M3E_PALETTE_H */
