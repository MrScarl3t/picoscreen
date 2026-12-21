/*
 * Purpose: reference HSL tonal palette generator (seed -> M3 Expressive role colours).
 * Ownership: private to libs/m3e; callers copy the returned role table.
 * Thread/reentrancy: pure functions, no shared mutable state.
 * Allocation/lifetime: no allocation; no globals.
 * Related: m3e_palette.h, m3e_tokens.c, m3e_color.h.
 */
#include "m3e_palette.h"

#include <math.h>

#include "m3e_color.h"

static uint32_t to_u8(double c) {
    double v = c * 255.0 + 0.5;
    if (v < 0.0)
        v = 0.0;
    if (v > 255.0)
        v = 255.0;
    return (uint32_t)v;
}

static double hue_channel(double m1, double m2, double h) {
    h -= floor(h);
    if (h < 1.0 / 6.0)
        return m1 + (m2 - m1) * h * 6.0;
    if (h < 0.5)
        return m2;
    if (h < 2.0 / 3.0)
        return m1 + (m2 - m1) * (2.0 / 3.0 - h) * 6.0;
    return m1;
}

/* CSS/JS hsl(h, s%, l%) -> 0xRRGGBB, matching the reference renderer. */
static uint32_t hsl_to_rgb(double hue_deg, double sat_pct, double light_pct) {
    double h = hue_deg / 360.0;
    double s = sat_pct / 100.0;
    double l = light_pct / 100.0;
    if (s <= 0.0) {
        uint32_t v = to_u8(l);
        return m3e__rgb_u32((uint8_t)v, (uint8_t)v, (uint8_t)v);
    }
    double m2 = l <= 0.5 ? l * (1.0 + s) : l + s - l * s;
    double m1 = 2.0 * l - m2;
    uint32_t r = to_u8(hue_channel(m1, m2, h + 1.0 / 3.0));
    uint32_t g = to_u8(hue_channel(m1, m2, h));
    uint32_t b = to_u8(hue_channel(m1, m2, h - 1.0 / 3.0));
    return m3e__rgb_u32((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

uint32_t m3e_hsl_to_rgb(double hue_deg, double sat_pct, double light_pct) {
    if (!isfinite(hue_deg))
        hue_deg = 0;
    if (!isfinite(sat_pct))
        sat_pct = 0;
    if (!isfinite(light_pct))
        light_pct = 0;
    hue_deg = fmod(hue_deg, 360.0);
    if (hue_deg < 0.0)
        hue_deg += 360.0;
    sat_pct = sat_pct < 0.0 ? 0.0 : sat_pct > 100.0 ? 100.0 : sat_pct;
    light_pct = light_pct < 0.0 ? 0.0 : light_pct > 100.0 ? 100.0 : light_pct;
    return hsl_to_rgb(hue_deg, sat_pct, light_pct);
}

uint32_t m3e__palette_hue_tone(double hue, double sat, double light, double chroma) {
    double s = sat * chroma;
    if (s < 0.0)
        s = 0.0;
    if (s > 100.0)
        s = 100.0;
    return hsl_to_rgb(hue, s, light);
}

void m3e__palette_seed(uint32_t seed_rgb, m3e_palette_seed_t *out) {
    if (!out)
        return;
    double r = (double)((seed_rgb >> 16) & 0xFFu) / 255.0;
    double g = (double)((seed_rgb >> 8) & 0xFFu) / 255.0;
    double b = (double)(seed_rgb & 0xFFu) / 255.0;
    double mx = fmax(r, fmax(g, b));
    double mn = fmin(r, fmin(g, b));
    double l = (mx + mn) / 2.0;
    double h = 0.0, s = 0.0;
    if (mx != mn) {
        double d = mx - mn;
        s = l > 0.5 ? d / (2.0 - mx - mn) : d / (mx + mn);
        if (mx == r)
            h = (g - b) / d + (g < b ? 6.0 : 0.0);
        else if (mx == g)
            h = (b - r) / d + 2.0;
        else
            h = (r - g) / d + 4.0;
        h /= 6.0;
    }
    double h360 = floor(h * 360.0 + 0.5);
    double s100 = floor(s * 100.0 + 0.5);
    double l100 = floor(l * 100.0 + 0.5);
    out->hue = h360 >= 360.0 ? 0.0 : h360;
    out->chroma = fmin(1.0, (s100 / 100.0) * fmin(1.0, fmin(l100 / 15.0, (100.0 - l100) / 15.0)));
}

uint32_t m3e__palette_tone(const m3e_palette_seed_t *seed, double sat, double light) {
    if (!seed)
        return 0x000000;
    return m3e__palette_hue_tone(seed->hue, sat, light, seed->chroma);
}

/* Exact reference dark roles for the shipped default seed (the :root block in
 * docs/reference/html/PicoScreen_V1_Pre20_simple_temp-v2.html). Only the roles
 * pinned here differ from the generated HSL path; every other seed, and light
 * mode, keeps the computed palette. Screens read these through m3e_color() and
 * never repeat the hexes. */
typedef struct {
    m3e_role_t role;
    uint32_t rgb;
} m3e_reference_role_t;

static const m3e_reference_role_t k_reference_dark[] = {
    {M3E_ROLE_SURFACE, 0x0F1218u},
    {M3E_ROLE_SURFACE_LOW, 0x151922u},
    {M3E_ROLE_SURFACE_CONTAINER, 0x1B202Bu},
    {M3E_ROLE_SURFACE_CONTAINER_HIGH, 0x242A38u},
    {M3E_ROLE_OUTLINE, 0x3A4356u},
    {M3E_ROLE_OUTLINE_VARIANT, 0x2F3747u},
    {M3E_ROLE_PRIMARY, 0x93C5FDu},
    {M3E_ROLE_ON_PRIMARY, 0x0F172Au},
    {M3E_ROLE_PRIMARY_CONTAINER, 0x1E3A8Au},
    {M3E_ROLE_ON_PRIMARY_CONTAINER, 0xDBEAFEu},
    {M3E_ROLE_ON_SURFACE, 0xE5E7EBu},
    {M3E_ROLE_ON_SURFACE_VARIANT, 0x9CA3AFu},
    {M3E_ROLE_ERROR, 0xDC2626u},
    {M3E_ROLE_ON_ERROR, 0xFFFFFFu},
    {M3E_ROLE_WARNING, 0xF97316u},
};

#define M3E_REFERENCE_DARK_SEED 0x3B82F6u
#define M3E_REFERENCE_DARK_COUNT (sizeof(k_reference_dark) / sizeof(k_reference_dark[0]))

static void apply_reference_dark(uint32_t out[M3E_ROLE_COUNT]) {
    for (unsigned i = 0; i < (unsigned)M3E_REFERENCE_DARK_COUNT; i++)
        out[k_reference_dark[i].role] = k_reference_dark[i].rgb;
}

void m3e__palette_build(uint32_t seed_rgb, bool dark, uint32_t out[M3E_ROLE_COUNT]) {
    if (!out)
        return;
    m3e_palette_seed_t seed;
    m3e__palette_seed(seed_rgb, &seed);
    double hue = seed.hue;
    double chroma = seed.chroma;

#define TONE(sat, light) m3e__palette_hue_tone(hue, (sat), (light), chroma)
#define TONE_H(h, sat, light) m3e__palette_hue_tone((h), (sat), (light), chroma)

    out[M3E_ROLE_PRIMARY] = TONE(78, dark ? 78 : 29);
    out[M3E_ROLE_ON_PRIMARY] = TONE(45, dark ? 12 : 98);
    out[M3E_ROLE_PRIMARY_CONTAINER] = TONE(55, dark ? 24 : 88);
    out[M3E_ROLE_ON_PRIMARY_CONTAINER] = TONE(75, dark ? 92 : 16);

    out[M3E_ROLE_SECONDARY] = TONE(34, dark ? 72 : 34);
    out[M3E_ROLE_ON_SECONDARY] = m3e__best_on(out[M3E_ROLE_SECONDARY]);
    out[M3E_ROLE_SECONDARY_CONTAINER] = TONE(30, dark ? 26 : 88);
    out[M3E_ROLE_ON_SECONDARY_CONTAINER] = TONE(60, dark ? 90 : 16);

    double th = fmod(hue + 60.0, 360.0);
    out[M3E_ROLE_TERTIARY] = TONE_H(th, 46, dark ? 72 : 34);
    out[M3E_ROLE_ON_TERTIARY] = m3e__best_on(out[M3E_ROLE_TERTIARY]);
    out[M3E_ROLE_TERTIARY_CONTAINER] = TONE_H(th, 40, dark ? 26 : 88);
    out[M3E_ROLE_ON_TERTIARY_CONTAINER] = TONE_H(th, 60, dark ? 90 : 16);

    out[M3E_ROLE_SURFACE] = TONE(18, dark ? 7 : 97);
    out[M3E_ROLE_SURFACE_LOW] = TONE(17, dark ? 10 : 95);
    /* Keep light cards visibly separated from the near-white page surface. */
    out[M3E_ROLE_SURFACE_CONTAINER] = TONE(16, dark ? 14 : 91);
    out[M3E_ROLE_SURFACE_CONTAINER_HIGH] = TONE(15, dark ? 19 : 84);
    out[M3E_ROLE_ON_SURFACE] = TONE(14, dark ? 93 : 12);
    out[M3E_ROLE_ON_SURFACE_VARIANT] = TONE(12, dark ? 72 : 32);
    out[M3E_ROLE_OUTLINE] = TONE(6, dark ? 60 : 50);
    out[M3E_ROLE_OUTLINE_VARIANT] = TONE(14, dark ? 25 : 76);

    out[M3E_ROLE_ERROR] = dark ? 0xEF4444u : 0xDC2626u;
    out[M3E_ROLE_ON_ERROR] = m3e__ensure_contrast(0xFFFFFFu, out[M3E_ROLE_ERROR], 3.0);
    out[M3E_ROLE_ERROR_CONTAINER] = TONE_H(25.0, 45, dark ? 28 : 90);
    out[M3E_ROLE_ON_ERROR_CONTAINER] = TONE_H(20.0, 30, dark ? 92 : 20);

    out[M3E_ROLE_WARNING] = dark ? TONE_H(70.0, 74, 78) : 0x92400Eu;
    out[M3E_ROLE_ON_WARNING] = m3e__best_on(out[M3E_ROLE_WARNING]);
    out[M3E_ROLE_SUCCESS] = TONE_H(145.0, 52, dark ? 62 : 34);
    out[M3E_ROLE_ON_SUCCESS] = m3e__best_on(out[M3E_ROLE_SUCCESS]);

    out[M3E_ROLE_SHADOW] = 0x000000u;
    out[M3E_ROLE_SCRIM] = 0x000000u;

    /* Keep text and outline readable for low-chroma seeds without moving known values. */
    out[M3E_ROLE_ON_SURFACE] =
        m3e__ensure_contrast(out[M3E_ROLE_ON_SURFACE], out[M3E_ROLE_SURFACE], 4.5);
    out[M3E_ROLE_ON_SURFACE_VARIANT] =
        m3e__ensure_contrast(out[M3E_ROLE_ON_SURFACE_VARIANT], out[M3E_ROLE_SURFACE], 4.5);
    out[M3E_ROLE_OUTLINE] = m3e__ensure_contrast(out[M3E_ROLE_OUTLINE], out[M3E_ROLE_SURFACE], 3.0);

    if (dark && seed_rgb == M3E_REFERENCE_DARK_SEED)
        apply_reference_dark(out);

#undef TONE
#undef TONE_H
}
