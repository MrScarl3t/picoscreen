/*
 * Purpose: builds Material 3 Expressive tonal role palettes and their shared lv_style_t tables.
 * Ownership: module-owned static tables; callers borrow const styles.
 * Thread/reentrancy: not thread-safe; call from the single UI thread after lv_init().
 * Allocation/lifetime: static storage only, no heap; styles live for the process.
 * Related: m3e_color.c, every m3e widget, lv_subject-based screen binding.
 */
#include "m3e/m3e_tokens.h"

#include "m3e_color.h"
#include "m3e_palette.h"

static uint32_t s_colors[M3E_ROLE_COUNT];
static lv_style_t s_bg[M3E_ROLE_COUNT];
static lv_style_t s_fill[M3E_ROLE_COUNT];
static lv_style_t s_fg[M3E_ROLE_COUNT];
static lv_style_t s_outline[M3E_ROLE_COUNT];
static lv_style_t s_text[M3E_TEXT_COUNT];
static lv_style_t s_shape[M3E_SHAPE_COUNT];
static uint32_t s_seed;
static m3e_mode_t s_mode;
static m3e_font_family_t s_font_family = M3E_FONT_SANS;
static bool s_style_ready;
static int8_t s_compact = -1; /* -1 auto, 0 forced normal, 1 forced compact */

static void build_palette(void) {
    m3e__palette_build(s_seed, s_mode == M3E_MODE_DARK, s_colors);
}

static bool is_base_font(const lv_font_t *font) {
    if (!font)
        return false;
#if LV_FONT_MONTSERRAT_10
    if (font == &lv_font_montserrat_10)
        return true;
#endif
#if LV_FONT_MONTSERRAT_12
    if (font == &lv_font_montserrat_12)
        return true;
#endif
#if LV_FONT_MONTSERRAT_14
    if (font == &lv_font_montserrat_14)
        return true;
#endif
#if LV_FONT_MONTSERRAT_16
    if (font == &lv_font_montserrat_16)
        return true;
#endif
#if LV_FONT_MONTSERRAT_20
    if (font == &lv_font_montserrat_20)
        return true;
#endif
#if LV_FONT_MONTSERRAT_24
    if (font == &lv_font_montserrat_24)
        return true;
#endif
#if LV_FONT_MONTSERRAT_28
    if (font == &lv_font_montserrat_28)
        return true;
#endif
    return false;
}

#if LV_FONT_UNSCII_16
static lv_font_t s_mono_font;
static bool s_mono_font_ready;

/* UNSCII 16 is ASCII-only; fall back to Montserrat for icons and symbols. */
static const lv_font_t *mono_font(void) {
    if (!s_mono_font_ready) {
        s_mono_font = lv_font_unscii_16;
#if LV_FONT_MONTSERRAT_14
        s_mono_font.fallback = &lv_font_montserrat_14;
#endif
        s_mono_font_ready = true;
    }
    return &s_mono_font;
}
#endif

const lv_font_t *m3e_font_resolve(const lv_font_t *font) {
#if LV_FONT_UNSCII_16
    if (s_font_family == M3E_FONT_MONO && is_base_font(font))
        return mono_font();
#endif
    return font;
}

void m3e_tokens_set_font_family(m3e_font_family_t family) {
    if (s_font_family == family)
        return;
    s_font_family = family == M3E_FONT_MONO ? M3E_FONT_MONO : M3E_FONT_SANS;
    if (!s_style_ready)
        return;
    static const lv_font_t *const base[M3E_TEXT_COUNT] = {
        &lv_font_montserrat_14, &lv_font_montserrat_16, &lv_font_montserrat_20,
        &lv_font_montserrat_28, &lv_font_montserrat_10, &lv_font_montserrat_12};
    for (int i = 0; i < M3E_TEXT_COUNT; i++)
        lv_style_set_text_font(&s_text[i], m3e_font_resolve(base[i]));
    lv_obj_report_style_change(NULL);
}

m3e_font_family_t m3e_tokens_font_family(void) {
    return s_font_family;
}

static void init_styles(void) {
    for (int i = 0; i < M3E_ROLE_COUNT; i++) {
        lv_style_init(&s_bg[i]);
        lv_style_set_bg_opa(&s_bg[i], LV_OPA_COVER);
        lv_style_set_bg_color(&s_bg[i], lv_color_hex(0xFFFFFF));
        lv_style_set_radius(&s_bg[i], 12);
        lv_style_set_pad_all(&s_bg[i], 12);
        lv_style_set_border_width(&s_bg[i], 0);

        lv_style_init(&s_fill[i]);
        lv_style_set_bg_opa(&s_fill[i], LV_OPA_COVER);
        lv_style_set_bg_color(&s_fill[i], lv_color_hex(0xFFFFFF));

        lv_style_init(&s_fg[i]);
        lv_style_set_text_color(&s_fg[i], lv_color_hex(0x000000));

        lv_style_init(&s_outline[i]);
        lv_style_set_border_width(&s_outline[i], 1);
        lv_style_set_border_opa(&s_outline[i], LV_OPA_COVER);
        lv_style_set_border_color(&s_outline[i], lv_color_hex(0x000000));
        lv_style_set_radius(&s_outline[i], 12);
    }
    const lv_font_t *fonts[M3E_TEXT_COUNT] = {&lv_font_montserrat_14, &lv_font_montserrat_16,
                                              &lv_font_montserrat_20, &lv_font_montserrat_28,
                                              &lv_font_montserrat_10, &lv_font_montserrat_12};
    for (int i = 0; i < M3E_TEXT_COUNT; i++) {
        lv_style_init(&s_text[i]);
        lv_style_set_text_font(&s_text[i], m3e_font_resolve(fonts[i]));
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
        lv_style_set_bg_color(&s_fill[i], c);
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

bool m3e_tokens_compact(void) {
    if (s_compact >= 0)
        return s_compact == 1;
    lv_display_t *disp = lv_display_get_default();
    if (!disp)
        return false;
    return lv_display_get_vertical_resolution(disp) < 400;
}

void m3e_tokens_set_compact(bool compact) {
    s_compact = compact ? 1 : 0;
}

int32_t m3e_shape_card_radius(void) {
    return m3e_tokens_compact() ? 12 : 16;
}

int32_t m3e_shape_modal_radius(void) {
    return m3e_tokens_compact() ? 18 : 22;
}

void m3e_style_apply_bg(lv_obj_t *obj, m3e_role_t role) {
    lv_obj_add_style(obj, m3e_bg_style(role), 0);
}

void m3e_style_apply_fill(lv_obj_t *obj, m3e_role_t role) {
    if (obj)
        lv_obj_add_style(obj, role_ok(role) ? &s_fill[role] : &s_fill[M3E_ROLE_SURFACE], 0);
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

lv_obj_t *m3e_rainbow_pill_create(lv_obj_t *parent, int32_t width, int32_t height) {
    static const uint8_t bands[7][3] = {
        {239, 68, 68}, {245, 158, 11}, {234, 179, 8},  {34, 197, 94},
        {6, 182, 212}, {59, 130, 246}, {139, 92, 246},
    };
    lv_obj_t *pill = lv_obj_create(parent);
    if (!pill)
        return NULL;
    lv_obj_set_size(pill, width, height);
    lv_obj_set_scrollable(pill, false);
    lv_obj_set_clickable(pill, false);
    lv_obj_set_style_bg_opa(pill, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pill, 0, 0);
    lv_obj_set_style_pad_all(pill, 0, 0);
    lv_obj_set_style_pad_row(pill, 0, 0);
    lv_obj_set_style_pad_column(pill, 0, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(pill, true, 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    for (int i = 0; i < 7; i++) {
        int32_t x0 = (width * i) / 7;
        int32_t x1 = (width * (i + 1)) / 7;
        int32_t band_w = x1 - x0;
        if (band_w < 1)
            band_w = 1;
        lv_obj_t *band = lv_obj_create(pill);
        if (!band)
            continue;
        lv_obj_set_scrollable(band, false);
        lv_obj_set_clickable(band, false);
        lv_obj_set_size(band, band_w, height);
        lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(band, lv_color_make(bands[i][0], bands[i][1], bands[i][2]), 0);
        lv_obj_set_style_bg_grad_opa(band, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(band, 0, 0);
        lv_obj_set_style_outline_width(band, 0, 0);
        lv_obj_set_style_shadow_width(band, 0, 0);
        lv_obj_set_style_pad_all(band, 0, 0);
        lv_obj_set_style_radius(band, 0, 0);
    }
    return pill;
}
