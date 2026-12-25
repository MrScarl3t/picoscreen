/*
 * Purpose: first-party HSL tonal palette generator and sRGB contrast helpers.
 * Ownership: pure C11 helpers; callers own the output role table.
 * Thread/reentrancy: pure functions, no shared mutable state.
 * Allocation/lifetime: no allocation and no globals.
 * Related: core/ps_ui_palette.h, ui/ps_ui_m3.c.
 */
#define PS_UI_PALETTE_HEADER "ps_ui_palette.h"
#include PS_UI_PALETTE_HEADER
#undef PS_UI_PALETTE_HEADER

#include <math.h>

#define PS_UI_COLOR_EPS 1e-6

static double clamp01(double v) {
    if (v < 0.0)
        return 0.0;
    if (v > 1.0)
        return 1.0;
    return v;
}

static double srgb_to_linear(double c) {
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

double ps_ui_color_linear_to_srgb(double c) {
    c = clamp01(c);
    return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
}

uint32_t ps_ui_color_rgb_u32(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

void ps_ui_color_rgb_split(uint32_t rgb, uint8_t *r, uint8_t *g, uint8_t *b) {
    if (r)
        *r = (uint8_t)(rgb >> 16);
    if (g)
        *g = (uint8_t)(rgb >> 8);
    if (b)
        *b = (uint8_t)rgb;
}

void ps_ui_color_srgb_to_xyz01(uint32_t rgb, double xyz[3]) {
    uint8_t r8, g8, b8;
    ps_ui_color_rgb_split(rgb, &r8, &g8, &b8);
    double r = srgb_to_linear(r8 / 255.0);
    double g = srgb_to_linear(g8 / 255.0);
    double b = srgb_to_linear(b8 / 255.0);
    xyz[0] = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b;
    xyz[1] = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    xyz[2] = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b;
}

bool ps_ui_color_xyz01_to_linear(const double xyz[3], double rgb[3]) {
    double r = 3.2404542 * xyz[0] - 1.5371385 * xyz[1] - 0.4985314 * xyz[2];
    double g = -0.9692660 * xyz[0] + 1.8760108 * xyz[1] + 0.0415560 * xyz[2];
    double b = 0.0556434 * xyz[0] - 0.2040259 * xyz[1] + 1.0572252 * xyz[2];
    bool inside = r >= -PS_UI_COLOR_EPS && r <= 1.0 + PS_UI_COLOR_EPS && g >= -PS_UI_COLOR_EPS &&
                  g <= 1.0 + PS_UI_COLOR_EPS && b >= -PS_UI_COLOR_EPS && b <= 1.0 + PS_UI_COLOR_EPS;
    rgb[0] = clamp01(r);
    rgb[1] = clamp01(g);
    rgb[2] = clamp01(b);
    return inside;
}

double ps_ui_color_luminance(uint32_t rgb) {
    double xyz[3];
    ps_ui_color_srgb_to_xyz01(rgb, xyz);
    return xyz[1];
}

double ps_ui_color_contrast(uint32_t fg, uint32_t bg) {
    double a = ps_ui_color_luminance(fg);
    double b = ps_ui_color_luminance(bg);
    if (a < b) {
        double t = a;
        a = b;
        b = t;
    }
    return (a + 0.05) / (b + 0.05);
}

uint32_t ps_ui_color_best_on(uint32_t bg) {
    double black = ps_ui_color_contrast(0x000000, bg);
    double white = ps_ui_color_contrast(0xFFFFFF, bg);
    return black >= white ? 0x000000 : 0xFFFFFF;
}

uint32_t ps_ui_color_ensure_contrast(uint32_t fg, uint32_t bg, double target) {
    if (ps_ui_color_contrast(fg, bg) >= target)
        return fg;
    uint32_t best = ps_ui_color_best_on(bg);
    return ps_ui_color_contrast(best, bg) >= target ? best : fg;
}

uint32_t ps_ui_color_blend(uint32_t a, uint32_t b, double t) {
    if (t < 0.0)
        t = 0.0;
    if (t > 1.0)
        t = 1.0;
    uint8_t ar, ag, ab, br, bg, bb;
    ps_ui_color_rgb_split(a, &ar, &ag, &ab);
    ps_ui_color_rgb_split(b, &br, &bg, &bb);
    uint8_t r = (uint8_t)(ar + (br - ar) * t);
    uint8_t g = (uint8_t)(ag + (bg - ag) * t);
    uint8_t bl = (uint8_t)(ab + (bb - ab) * t);
    return ps_ui_color_rgb_u32(r, g, bl);
}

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

static uint32_t hsl_to_rgb(double hue_deg, double sat_pct, double light_pct) {
    double h = hue_deg / 360.0;
    double s = sat_pct / 100.0;
    double l = light_pct / 100.0;
    if (s <= 0.0) {
        uint32_t v = to_u8(l);
        return ps_ui_color_rgb_u32((uint8_t)v, (uint8_t)v, (uint8_t)v);
    }
    double m2 = l <= 0.5 ? l * (1.0 + s) : l + s - l * s;
    double m1 = 2.0 * l - m2;
    uint32_t r = to_u8(hue_channel(m1, m2, h + 1.0 / 3.0));
    uint32_t g = to_u8(hue_channel(m1, m2, h));
    uint32_t b = to_u8(hue_channel(m1, m2, h - 1.0 / 3.0));
    return ps_ui_color_rgb_u32((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

uint32_t ps_ui_palette_hsl_to_rgb(double hue_deg, double sat_pct, double light_pct) {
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

uint32_t ps_ui_palette_hue_tone(double hue, double sat, double light, double chroma) {
    double s = sat * chroma;
    if (s < 0.0)
        s = 0.0;
    if (s > 100.0)
        s = 100.0;
    return hsl_to_rgb(hue, s, light);
}

void ps_ui_palette_seed(uint32_t seed_rgb, ps_ui_palette_seed_t *out) {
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

uint32_t ps_ui_palette_tone(const ps_ui_palette_seed_t *seed, double sat, double light) {
    if (!seed)
        return 0x000000;
    return ps_ui_palette_hue_tone(seed->hue, sat, light, seed->chroma);
}

typedef struct {
    ps_ui_palette_role_t role;
    uint32_t rgb;
} ps_ui_reference_role_t;

static const ps_ui_reference_role_t k_reference_dark[] = {
    {PS_UI_PALETTE_ROLE_SURFACE, 0x0F1218u},
    {PS_UI_PALETTE_ROLE_SURFACE_LOW, 0x151922u},
    {PS_UI_PALETTE_ROLE_SURFACE_CONTAINER, 0x1B202Bu},
    {PS_UI_PALETTE_ROLE_SURFACE_CONTAINER_HIGH, 0x242A38u},
    {PS_UI_PALETTE_ROLE_OUTLINE, 0x3A4356u},
    {PS_UI_PALETTE_ROLE_OUTLINE_VARIANT, 0x2F3747u},
    {PS_UI_PALETTE_ROLE_PRIMARY, 0x93C5FDu},
    {PS_UI_PALETTE_ROLE_ON_PRIMARY, 0x0F172Au},
    {PS_UI_PALETTE_ROLE_PRIMARY_CONTAINER, 0x1E3A8Au},
    {PS_UI_PALETTE_ROLE_ON_PRIMARY_CONTAINER, 0xDBEAFEu},
    {PS_UI_PALETTE_ROLE_ON_SURFACE, 0xE5E7EBu},
    {PS_UI_PALETTE_ROLE_ON_SURFACE_VARIANT, 0x9CA3AFu},
    {PS_UI_PALETTE_ROLE_ERROR, 0xDC2626u},
    {PS_UI_PALETTE_ROLE_ON_ERROR, 0xFFFFFFu},
    {PS_UI_PALETTE_ROLE_WARNING, 0xF97316u},
};

#define PS_UI_REFERENCE_DARK_SEED 0x3B82F6u
#define PS_UI_REFERENCE_DARK_COUNT (sizeof(k_reference_dark) / sizeof(k_reference_dark[0]))

static void apply_reference_dark(uint32_t out[PS_UI_PALETTE_ROLE_COUNT]) {
    for (unsigned i = 0; i < (unsigned)PS_UI_REFERENCE_DARK_COUNT; i++)
        out[k_reference_dark[i].role] = k_reference_dark[i].rgb;
}

void ps_ui_palette_build(uint32_t seed_rgb, bool dark, uint32_t out[PS_UI_PALETTE_ROLE_COUNT]) {
    if (!out)
        return;
    ps_ui_palette_seed_t seed;
    ps_ui_palette_seed(seed_rgb, &seed);
    double hue = seed.hue;
    double chroma = seed.chroma;

#define TONE(sat, light) ps_ui_palette_hue_tone(hue, (sat), (light), chroma)
#define TONE_H(h, sat, light) ps_ui_palette_hue_tone((h), (sat), (light), chroma)

    out[PS_UI_PALETTE_ROLE_PRIMARY] = TONE(78, dark ? 78 : 29);
    out[PS_UI_PALETTE_ROLE_ON_PRIMARY] = TONE(45, dark ? 12 : 98);
    out[PS_UI_PALETTE_ROLE_PRIMARY_CONTAINER] = TONE(55, dark ? 24 : 88);
    out[PS_UI_PALETTE_ROLE_ON_PRIMARY_CONTAINER] = TONE(75, dark ? 92 : 16);

    out[PS_UI_PALETTE_ROLE_SECONDARY] = TONE(34, dark ? 72 : 34);
    out[PS_UI_PALETTE_ROLE_ON_SECONDARY] = ps_ui_color_best_on(out[PS_UI_PALETTE_ROLE_SECONDARY]);
    out[PS_UI_PALETTE_ROLE_SECONDARY_CONTAINER] = TONE(30, dark ? 26 : 88);
    out[PS_UI_PALETTE_ROLE_ON_SECONDARY_CONTAINER] = TONE(60, dark ? 90 : 16);

    double th = fmod(hue + 60.0, 360.0);
    out[PS_UI_PALETTE_ROLE_TERTIARY] = TONE_H(th, 46, dark ? 72 : 34);
    out[PS_UI_PALETTE_ROLE_ON_TERTIARY] = ps_ui_color_best_on(out[PS_UI_PALETTE_ROLE_TERTIARY]);
    out[PS_UI_PALETTE_ROLE_TERTIARY_CONTAINER] = TONE_H(th, 40, dark ? 26 : 88);
    out[PS_UI_PALETTE_ROLE_ON_TERTIARY_CONTAINER] = TONE_H(th, 60, dark ? 90 : 16);

    out[PS_UI_PALETTE_ROLE_SURFACE] = TONE(18, dark ? 7 : 97);
    out[PS_UI_PALETTE_ROLE_SURFACE_LOW] = TONE(17, dark ? 10 : 95);
    out[PS_UI_PALETTE_ROLE_SURFACE_CONTAINER] = TONE(16, dark ? 14 : 91);
    out[PS_UI_PALETTE_ROLE_SURFACE_CONTAINER_HIGH] = TONE(15, dark ? 19 : 84);
    out[PS_UI_PALETTE_ROLE_ON_SURFACE] = TONE(14, dark ? 93 : 12);
    out[PS_UI_PALETTE_ROLE_ON_SURFACE_VARIANT] = TONE(12, dark ? 72 : 32);
    out[PS_UI_PALETTE_ROLE_OUTLINE] = TONE(6, dark ? 60 : 50);
    out[PS_UI_PALETTE_ROLE_OUTLINE_VARIANT] = TONE(14, dark ? 25 : 76);

    out[PS_UI_PALETTE_ROLE_ERROR] = dark ? 0xEF4444u : 0xDC2626u;
    out[PS_UI_PALETTE_ROLE_ON_ERROR] =
        ps_ui_color_ensure_contrast(0xFFFFFFu, out[PS_UI_PALETTE_ROLE_ERROR], 3.0);
    out[PS_UI_PALETTE_ROLE_ERROR_CONTAINER] = TONE_H(25.0, 45, dark ? 28 : 90);
    out[PS_UI_PALETTE_ROLE_ON_ERROR_CONTAINER] = TONE_H(20.0, 30, dark ? 92 : 20);

    out[PS_UI_PALETTE_ROLE_WARNING] = dark ? TONE_H(70.0, 74, 78) : 0x92400Eu;
    out[PS_UI_PALETTE_ROLE_ON_WARNING] = ps_ui_color_best_on(out[PS_UI_PALETTE_ROLE_WARNING]);
    out[PS_UI_PALETTE_ROLE_SUCCESS] = TONE_H(145.0, 52, dark ? 62 : 34);
    out[PS_UI_PALETTE_ROLE_ON_SUCCESS] = ps_ui_color_best_on(out[PS_UI_PALETTE_ROLE_SUCCESS]);

    out[PS_UI_PALETTE_ROLE_SHADOW] = 0x000000u;
    out[PS_UI_PALETTE_ROLE_SCRIM] = 0x000000u;

    out[PS_UI_PALETTE_ROLE_ON_SURFACE] = ps_ui_color_ensure_contrast(
        out[PS_UI_PALETTE_ROLE_ON_SURFACE], out[PS_UI_PALETTE_ROLE_SURFACE], 4.5);
    out[PS_UI_PALETTE_ROLE_ON_SURFACE_VARIANT] = ps_ui_color_ensure_contrast(
        out[PS_UI_PALETTE_ROLE_ON_SURFACE_VARIANT], out[PS_UI_PALETTE_ROLE_SURFACE], 4.5);
    out[PS_UI_PALETTE_ROLE_OUTLINE] = ps_ui_color_ensure_contrast(
        out[PS_UI_PALETTE_ROLE_OUTLINE], out[PS_UI_PALETTE_ROLE_SURFACE], 3.0);

    if (dark && seed_rgb == PS_UI_REFERENCE_DARK_SEED)
        apply_reference_dark(out);

#undef TONE
#undef TONE_H
}
