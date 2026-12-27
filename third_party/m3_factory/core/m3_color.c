#include "m3_color.h"
#include "m3_dynamic_color_hct.h"

static lv_color_t tone(double hue, double chroma, double lightness) {
    return m3_hct_palette_tone((m3_hct_palette_t){hue, chroma}, lightness);
}

m3_colors_t m3_colors(lv_color_t seed, m3_mode_t mode) {
    const m3_hct_palette_t seed_hct = m3_hct_palette_from_seed(seed);
    const double hue = seed_hct.chroma < 3.0 ? 297.9 : seed_hct.hue;
    bool dark = mode == M3_DARK || mode == M3_HIGH_CONTRAST_DARK;
    bool hc = mode == M3_HIGH_CONTRAST_LIGHT || mode == M3_HIGH_CONTRAST_DARK;
    double accent = dark ? (hc ? 90.0 : 80.0) : (hc ? 25.0 : 40.0);
    double on_accent = dark ? (hc ? 4.0 : 20.0) : 100.0;
    double container = dark ? (hc ? 22.0 : 30.0) : (hc ? 95.0 : 90.0);
    double on_container = dark ? (hc ? 100.0 : 90.0) : (hc ? 4.0 : 10.0);
#define ACCENTS(role, h, c)                                         \
    .role = tone(h, c, accent), .on_##role = tone(h, c, on_accent), \
    .role##_container = tone(h, c, container), .on_##role##_container = tone(h, c, on_container)
#define FIXED(role, h, c)                                                   \
    .role##_fixed = tone(h, c, 90.0), .role##_fixed_dim = tone(h, c, 80.0), \
    .on_##role##_fixed = tone(h, c, 10.0), .on_##role##_fixed_variant = tone(h, c, 30.0)
#define N(t) tone(hue, 6.0, t)
#define NV(t) tone(hue, 12.0, t)
    return (m3_colors_t){
        ACCENTS(primary, hue, 54.0),
        ACCENTS(secondary, hue, 20.0),
        ACCENTS(tertiary, hue + 60.0, 32.0),
        ACCENTS(error, 25.0, 70.0),
        FIXED(primary, hue, 54.0),
        FIXED(secondary, hue, 20.0),
        FIXED(tertiary, hue + 60.0, 32.0),
        .surface = N(dark ? 6.0 : 98.0),
        .on_surface = N(dark ? (hc ? 100.0 : 90.0) : (hc ? 0.0 : 10.0)),
        .surface_variant = NV(dark ? 30.0 : 90.0),
        .on_surface_variant = NV(dark ? (hc ? 95.0 : 80.0) : (hc ? 14.0 : 30.0)),
        .surface_bright = N(dark ? 24.0 : 98.0),
        .surface_dim = N(dark ? 6.0 : 87.0),
        .surface_tint = tone(hue, 54.0, accent),
        .surface_container_lowest = N(dark ? 4.0 : 100.0),
        .surface_container_low = N(dark ? 10.0 : 96.0),
        .surface_container = N(dark ? 12.0 : 94.0),
        .surface_container_high = N(dark ? 17.0 : 92.0),
        .surface_container_highest = N(dark ? 22.0 : 90.0),
        .inverse_surface = N(dark ? 90.0 : 20.0),
        .inverse_on_surface = N(dark ? 20.0 : 95.0),
        .inverse_primary = tone(hue, 54.0, dark ? 40.0 : 80.0),
        .outline = NV(dark ? (hc ? 90.0 : 60.0) : (hc ? 28.0 : 50.0)),
        .outline_variant = NV(dark ? 30.0 : 80.0),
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
