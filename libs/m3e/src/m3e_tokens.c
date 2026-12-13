/*
 * Purpose: builds Material 3 Expressive tonal role palettes and their shared lv_style_t tables.
 * Ownership: module-owned static tables; callers borrow const styles.
 * Thread/reentrancy: not thread-safe; call from the single UI thread after lv_init().
 * Allocation/lifetime: static storage only, no heap; styles live for the process.
 * Related: m3e_color.c, every m3e widget, lv_subject-based screen binding.
 */
#include "m3e/m3e_tokens.h"

#include "m3e_color.h"
#include "m3e_hct.h"

#include <math.h>

static uint32_t s_colors[M3E_ROLE_COUNT];
static lv_style_t s_bg[M3E_ROLE_COUNT];
static lv_style_t s_fg[M3E_ROLE_COUNT];
static lv_style_t s_outline[M3E_ROLE_COUNT];
static lv_style_t s_text[M3E_TEXT_COUNT];
static lv_style_t s_shape[M3E_SHAPE_COUNT];
static uint32_t s_seed;
static m3e_mode_t s_mode;
static bool s_style_ready;

static double tone_mix(double base, double chroma, double hue) {
    return (double)m3e__hct_from(base, chroma, hue);
}

static void build_palette(void) {
    double h = 0.0, c = 0.0;
    m3e__hct_seed(s_seed, &h, &c);
    if (c < 4.0)
        h = 230.0;
    double cp = fmin(fmax(c, 24.0), 64.0);
    double cs = fmin(fmax(c * 0.40, 10.0), 28.0);
    double ct = fmin(fmax(c * 0.70, 14.0), 52.0);
    double cn = fmin(fmax(c * 0.08, 0.0), 4.0);
    const double ce = 70.0, cw = 60.0, csucc = 44.0;
    const double he = 25.0, hw = 70.0, hsucc = 145.0;
    bool dark = s_mode == M3E_MODE_DARK;
    double t_primary = dark ? 80.0 : 40.0;
    double t_container = dark ? 30.0 : 90.0;
    double t_on_container = dark ? 90.0 : 10.0;

    s_colors[M3E_ROLE_PRIMARY] = tone_mix(t_primary, dark ? cp * 0.70 : cp, h);
    s_colors[M3E_ROLE_ON_PRIMARY] = m3e__best_on(s_colors[M3E_ROLE_PRIMARY]);
    s_colors[M3E_ROLE_PRIMARY_CONTAINER] = tone_mix(t_container, dark ? cp * 0.50 : cp * 0.55, h);
    s_colors[M3E_ROLE_ON_PRIMARY_CONTAINER] = tone_mix(t_on_container, dark ? 0.0 : cp * 0.18, h);

    s_colors[M3E_ROLE_SECONDARY] = tone_mix(t_primary, dark ? cs * 0.80 : cs, h);
    s_colors[M3E_ROLE_ON_SECONDARY] = m3e__best_on(s_colors[M3E_ROLE_SECONDARY]);
    s_colors[M3E_ROLE_SECONDARY_CONTAINER] = tone_mix(t_container, cs * 0.50, h);
    s_colors[M3E_ROLE_ON_SECONDARY_CONTAINER] = tone_mix(t_on_container, cs * 0.20, h);

    s_colors[M3E_ROLE_TERTIARY] = tone_mix(t_primary, dark ? ct * 0.70 : ct, h + 60.0);
    s_colors[M3E_ROLE_ON_TERTIARY] = m3e__best_on(s_colors[M3E_ROLE_TERTIARY]);
    s_colors[M3E_ROLE_TERTIARY_CONTAINER] = tone_mix(t_container, ct * 0.50, h + 60.0);
    s_colors[M3E_ROLE_ON_TERTIARY_CONTAINER] = tone_mix(t_on_container, ct * 0.20, h + 60.0);

    s_colors[M3E_ROLE_SURFACE] = tone_mix(dark ? 6.0 : 98.0, cn, h);
    s_colors[M3E_ROLE_SURFACE_LOW] = tone_mix(dark ? 9.0 : 96.0, cn, h);
    s_colors[M3E_ROLE_SURFACE_CONTAINER] = tone_mix(dark ? 12.0 : 94.0, cn, h);
    s_colors[M3E_ROLE_SURFACE_CONTAINER_HIGH] = tone_mix(dark ? 17.0 : 90.0, cn, h);
    s_colors[M3E_ROLE_ON_SURFACE] = tone_mix(dark ? 90.0 : 10.0, cn, h);
    s_colors[M3E_ROLE_ON_SURFACE_VARIANT] = tone_mix(dark ? 80.0 : 30.0, cn, h);
    s_colors[M3E_ROLE_OUTLINE] = tone_mix(dark ? 60.0 : 50.0, cn, h);
    s_colors[M3E_ROLE_OUTLINE_VARIANT] = tone_mix(dark ? 30.0 : 80.0, cn, h);

    s_colors[M3E_ROLE_ERROR] = tone_mix(t_primary, dark ? ce * 0.70 : ce, he);
    s_colors[M3E_ROLE_ON_ERROR] = m3e__best_on(s_colors[M3E_ROLE_ERROR]);
    s_colors[M3E_ROLE_ERROR_CONTAINER] = tone_mix(t_container, ce * 0.40, he);
    s_colors[M3E_ROLE_ON_ERROR_CONTAINER] = tone_mix(t_on_container, ce * 0.15, he);

    s_colors[M3E_ROLE_WARNING] = tone_mix(t_primary, dark ? cw * 0.70 : cw, hw);
    s_colors[M3E_ROLE_ON_WARNING] = m3e__best_on(s_colors[M3E_ROLE_WARNING]);
    s_colors[M3E_ROLE_SUCCESS] = tone_mix(dark ? 80.0 : 38.0, csucc, hsucc);
    s_colors[M3E_ROLE_ON_SUCCESS] = m3e__best_on(s_colors[M3E_ROLE_SUCCESS]);

    s_colors[M3E_ROLE_SHADOW] = 0x000000;
    s_colors[M3E_ROLE_SCRIM] = 0x000000;

    s_colors[M3E_ROLE_ON_SURFACE] =
        m3e__ensure_contrast(s_colors[M3E_ROLE_ON_SURFACE], s_colors[M3E_ROLE_SURFACE], 4.5);
    s_colors[M3E_ROLE_ON_SURFACE_VARIANT] = m3e__ensure_contrast(
        s_colors[M3E_ROLE_ON_SURFACE_VARIANT], s_colors[M3E_ROLE_SURFACE], 4.5);
    s_colors[M3E_ROLE_OUTLINE] =
        m3e__ensure_contrast(s_colors[M3E_ROLE_OUTLINE], s_colors[M3E_ROLE_SURFACE], 3.0);
}

static void init_styles(void) {
    for (int i = 0; i < M3E_ROLE_COUNT; i++) {
        lv_style_init(&s_bg[i]);
        lv_style_set_bg_opa(&s_bg[i], LV_OPA_COVER);
        lv_style_set_bg_color(&s_bg[i], lv_color_hex(0xFFFFFF));
        lv_style_set_radius(&s_bg[i], 12);
        lv_style_set_pad_all(&s_bg[i], 12);
        lv_style_set_border_width(&s_bg[i], 0);

        lv_style_init(&s_fg[i]);
        lv_style_set_text_color(&s_fg[i], lv_color_hex(0x000000));

        lv_style_init(&s_outline[i]);
        lv_style_set_border_width(&s_outline[i], 1);
        lv_style_set_border_opa(&s_outline[i], LV_OPA_COVER);
        lv_style_set_border_color(&s_outline[i], lv_color_hex(0x000000));
        lv_style_set_radius(&s_outline[i], 12);
    }
    const lv_font_t *fonts[M3E_TEXT_COUNT] = {&lv_font_montserrat_14, &lv_font_montserrat_16,
                                              &lv_font_montserrat_20, &lv_font_montserrat_28};
    for (int i = 0; i < M3E_TEXT_COUNT; i++) {
        lv_style_init(&s_text[i]);
        lv_style_set_text_font(&s_text[i], fonts[i]);
        lv_style_set_text_color(&s_text[i], lv_color_hex(0x000000));
    }
    static const int32_t radii[M3E_SHAPE_COUNT] = {0, 4, 8, 12, 16, 20, 28, LV_RADIUS_CIRCLE};
    for (int i = 0; i < M3E_SHAPE_COUNT; i++) {
        lv_style_init(&s_shape[i]);
        lv_style_set_radius(&s_shape[i], radii[i]);
    }
    s_style_ready = true;
}

static void apply_styles(void) {
    for (int i = 0; i < M3E_ROLE_COUNT; i++) {
        lv_color_t c = lv_color_hex(s_colors[i]);
        lv_style_set_bg_color(&s_bg[i], c);
        lv_style_set_text_color(&s_fg[i], c);
        lv_style_set_border_color(&s_outline[i], c);
    }
    lv_color_t surface_text = lv_color_hex(s_colors[M3E_ROLE_ON_SURFACE]);
    for (int i = 0; i < M3E_TEXT_COUNT; i++)
        lv_style_set_text_color(&s_text[i], surface_text);
    lv_obj_report_style_change(NULL);
}

void m3e_tokens_init(uint32_t seed_rgb, m3e_mode_t mode) {
    s_seed = seed_rgb;
    s_mode = mode;
    if (!s_style_ready)
        init_styles();
    build_palette();
    apply_styles();
}

void m3e_tokens_retheme(uint32_t seed_rgb, m3e_mode_t mode) {
    m3e_tokens_init(seed_rgb, mode);
}

void m3e_tokens_set_seed(uint32_t seed_rgb) {
    m3e_tokens_init(seed_rgb, s_mode);
}

void m3e_tokens_set_mode(m3e_mode_t mode) {
    m3e_tokens_init(s_seed, mode);
}

uint32_t m3e_tokens_seed(void) {
    return s_seed;
}

m3e_mode_t m3e_tokens_mode(void) {
    return s_mode;
}

static bool role_ok(m3e_role_t role) {
    return (unsigned)role < (unsigned)M3E_ROLE_COUNT;
}

static bool shape_ok(m3e_shape_t shape) {
    return (unsigned)shape < (unsigned)M3E_SHAPE_COUNT;
}

static bool text_ok(m3e_text_role_t role) {
    return (unsigned)role < (unsigned)M3E_TEXT_COUNT;
}

uint32_t m3e_color_hex(m3e_role_t role) {
    return role_ok(role) ? s_colors[role] : 0;
}

lv_color_t m3e_color(m3e_role_t role) {
    return lv_color_hex(m3e_color_hex(role));
}

double m3e_role_contrast(m3e_role_t fg, m3e_role_t bg) {
    return m3e__contrast(m3e_color_hex(fg), m3e_color_hex(bg));
}

const lv_style_t *m3e_bg_style(m3e_role_t role) {
    return role_ok(role) ? &s_bg[role] : &s_bg[M3E_ROLE_SURFACE];
}

const lv_style_t *m3e_fg_style(m3e_role_t role) {
    return role_ok(role) ? &s_fg[role] : &s_fg[M3E_ROLE_ON_SURFACE];
}

const lv_style_t *m3e_outline_style(m3e_role_t role) {
    return role_ok(role) ? &s_outline[role] : &s_outline[M3E_ROLE_OUTLINE];
}

const lv_style_t *m3e_shape_style(m3e_shape_t shape) {
    return shape_ok(shape) ? &s_shape[shape] : &s_shape[M3E_SHAPE_MD];
}

const lv_style_t *m3e_text_style(m3e_text_role_t role) {
    return text_ok(role) ? &s_text[role] : &s_text[M3E_TEXT_BODY];
}

int32_t m3e_shape_radius(m3e_shape_t shape) {
    static const int32_t radii[M3E_SHAPE_COUNT] = {0, 4, 8, 12, 16, 20, 28, LV_RADIUS_CIRCLE};
    return shape_ok(shape) ? radii[shape] : 12;
}

int32_t m3e_space(int32_t units) {
    int64_t v = (int64_t)units * 4;
    if (v > INT32_MAX)
        v = INT32_MAX;
    if (v < INT32_MIN)
        v = INT32_MIN;
    return (int32_t)v;
}

void m3e_style_apply_bg(lv_obj_t *obj, m3e_role_t role) {
    lv_obj_add_style(obj, m3e_bg_style(role), 0);
}

void m3e_style_apply_fg(lv_obj_t *obj, m3e_role_t role) {
    lv_obj_add_style(obj, m3e_fg_style(role), 0);
}

void m3e_style_apply_outline(lv_obj_t *obj, m3e_role_t role) {
    lv_obj_add_style(obj, m3e_outline_style(role), 0);
}

void m3e_style_apply_shape(lv_obj_t *obj, m3e_shape_t shape) {
    lv_obj_add_style(obj, m3e_shape_style(shape), 0);
}

void m3e_style_apply_text(lv_obj_t *obj, m3e_text_role_t text_role, m3e_role_t color_role) {
    lv_obj_add_style(obj, m3e_text_style(text_role), 0);
    lv_obj_add_style(obj, m3e_fg_style(color_role), 0);
}

lv_obj_t *m3e_label_create(lv_obj_t *parent, const char *text, m3e_text_role_t text_role,
                           m3e_role_t color_role) {
    lv_obj_t *label = lv_label_create(parent);
    m3e_style_apply_text(label, text_role, color_role);
    lv_label_set_text(label, text ? text : "");
    return label;
}
