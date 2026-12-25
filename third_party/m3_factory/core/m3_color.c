#include "m3_color.h"
#include <math.h>

typedef struct {
    float r, g, b;
} rgb_t;

static float linear(uint8_t channel) {
    float x = (float)channel / 255.0F;
    return x <= 0.04045F ? x / 12.92F : powf((x + 0.055F) / 1.055F, 2.4F);
}

static uint8_t encode(float x) {
    x = fmaxf(0, fminf(1, x));
    float srgb = x <= 0.0031308F ? x * 12.92F : 1.055F * powf(x, 1.0F / 2.4F) - 0.055F;
    return (uint8_t)lroundf(srgb * 255);
}

static float lab_f(float x) {
    return x > 0.008856F ? cbrtf(x) : 7.787F * x + 16.0F / 116.0F;
}

static float lab_inverse(float x) {
    return x > 0.206897F ? x * x * x : (x - 16.0F / 116.0F) / 7.787F;
}

static float seed_hue(lv_color_t seed) {
    float r = linear(seed.red), g = linear(seed.green), b = linear(seed.blue);
    float x = lab_f((0.412456F * r + 0.357576F * g + 0.180438F * b) / 0.95047F);
    float y = lab_f(0.212673F * r + 0.715152F * g + 0.072175F * b);
    float z = lab_f((0.019334F * r + 0.119192F * g + 0.950304F * b) / 1.08883F);
    float a = 500 * (x - y), yellow = 200 * (y - z);
    return hypotf(a, yellow) < 3 ? 5.2F : atan2f(yellow, a);
}

static rgb_t lab_rgb(float fy, float a, float b) {
    float x = 0.95047F * lab_inverse(fy + a / 500);
    float y = lab_inverse(fy);
    float z = 1.08883F * lab_inverse(fy - b / 200);
    return (rgb_t){3.240454F * x - 1.537139F * y - 0.498531F * z,
                   -0.969266F * x + 1.876011F * y + 0.041556F * z,
                   0.055643F * x - 0.204026F * y + 1.057225F * z};
}

static lv_color_t tone(float hue, float chroma, float lightness) {
    float fy = (lightness + 16) / 116;
    float a = cosf(hue), b = sinf(hue), lo = 0, hi = chroma;
    for (unsigned i = 0; i < 12; ++i) {
        float mid = (lo + hi) / 2;
        rgb_t rgb = lab_rgb(fy, a * mid, b * mid);
        if (rgb.r >= 0 && rgb.r <= 1 && rgb.g >= 0 && rgb.g <= 1 && rgb.b >= 0 && rgb.b <= 1)
            lo = mid;
        else
            hi = mid;
    }
    rgb_t rgb = lab_rgb(fy, a * lo, b * lo);
    return lv_color_make(encode(rgb.r), encode(rgb.g), encode(rgb.b));
}

m3_colors_t m3_colors(lv_color_t seed, m3_mode_t mode) {
    float hue = seed_hue(seed);
    bool dark = mode == M3_DARK || mode == M3_HIGH_CONTRAST_DARK;
    bool hc = mode == M3_HIGH_CONTRAST_LIGHT || mode == M3_HIGH_CONTRAST_DARK;
    float accent = dark ? (hc ? 90 : 80) : (hc ? 25 : 40);
    float on_accent = dark ? (hc ? 4 : 20) : 100;
    float container = dark ? (hc ? 22 : 30) : (hc ? 95 : 90);
    float on_container = dark ? (hc ? 100 : 90) : (hc ? 4 : 10);
#define ACCENTS(role, h, c)                                         \
    .role = tone(h, c, accent), .on_##role = tone(h, c, on_accent), \
    .role##_container = tone(h, c, container), .on_##role##_container = tone(h, c, on_container)
#define FIXED(role, h, c)                                               \
    .role##_fixed = tone(h, c, 90), .role##_fixed_dim = tone(h, c, 80), \
    .on_##role##_fixed = tone(h, c, 10), .on_##role##_fixed_variant = tone(h, c, 30)
#define N(t) tone(hue, 6, t)
#define NV(t) tone(hue, 12, t)
    return (m3_colors_t){
        ACCENTS(primary, hue, 54),
        ACCENTS(secondary, hue, 20),
        ACCENTS(tertiary, (hue + 1.0472F), 32),
        ACCENTS(error, 0.45F, 70),
        FIXED(primary, hue, 54),
        FIXED(secondary, hue, 20),
        FIXED(tertiary, (hue + 1.0472F), 32),
        .surface = N(dark ? 6 : 98),
        .on_surface = N(dark ? (hc ? 100 : 90) : (hc ? 0 : 10)),
        .surface_variant = NV(dark ? 30 : 90),
        .on_surface_variant = NV(dark ? (hc ? 95 : 80) : (hc ? 14 : 30)),
        .surface_bright = N(dark ? 24 : 98),
        .surface_dim = N(dark ? 6 : 87),
        .surface_tint = tone(hue, 54, accent),
        .surface_container_lowest = N(dark ? 4 : 100),
        .surface_container_low = N(dark ? 10 : 96),
        .surface_container = N(dark ? 12 : 94),
        .surface_container_high = N(dark ? 17 : 92),
        .surface_container_highest = N(dark ? 22 : 90),
        .inverse_surface = N(dark ? 90 : 20),
        .inverse_on_surface = N(dark ? 20 : 95),
        .inverse_primary = tone(hue, 54, dark ? 40 : 80),
        .outline = NV(dark ? (hc ? 90 : 60) : (hc ? 28 : 50)),
        .outline_variant = NV(dark ? 30 : 80),
        .scrim = lv_color_black(),
        .shadow = lv_color_black(),
    };
#undef NV
#undef N
#undef FIXED
#undef ACCENTS
}

lv_opa_t m3_state_alpha(m3_interaction_t interaction) {
    static const lv_opa_t opacities[] = {0, 20, 26, 26, 41};
    return (unsigned)interaction <= M3_DRAG ? opacities[interaction] : LV_OPA_TRANSP;
}
