/*
 * Purpose: builds Material 3 Expressive tonal palettes, shared styles, and dp scaling.
 * Ownership: module-owned static tables; callers borrow const styles.
 * Thread/reentrancy: not thread-safe; call from the single UI thread after lv_init().
 * Allocation/lifetime: static storage only, no heap; styles live for the process.
 * Related: m3e_color.c, every m3e widget, lv_subject-based screen binding.
 */
#include "m3e/m3e_tokens.h"

#include "m3e_color.h"
#include "m3e_palette.h"

typedef struct m3e_font_entry {
    int32_t px;
    const lv_font_t *font;
} m3e_font_entry_t;

static const m3e_font_entry_t s_fonts[] = {
    {10, &lv_font_montserrat_10}, {12, &lv_font_montserrat_12}, {14, &lv_font_montserrat_14},
    {16, &lv_font_montserrat_16}, {20, &lv_font_montserrat_20}, {24, &lv_font_montserrat_24},
    {28, &lv_font_montserrat_28}, {30, &lv_font_montserrat_30}, {34, &lv_font_montserrat_34},
    {36, &lv_font_montserrat_36},
};
#define M3E_FONT_ENTRIES ((int32_t)(sizeof(s_fonts) / sizeof(s_fonts[0])))
static const int32_t s_default_px[M3E_TEXT_COUNT] = {14, 16, 20, 28, 10, 12};
static const int32_t s_shape_px[M3E_SHAPE_COUNT] = {0, 4, 8, 12, 16, 20, 28, LV_RADIUS_CIRCLE};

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
static int32_t s_scale_pct = 100;
static bool s_style_ready;
static int8_t s_compact = -1; /* -1 auto, 0 forced normal, 1 forced compact */
static void apply_metrics(void);

int32_t m3e_scale_px(int32_t px) {
    int64_t v = (int64_t)px * s_scale_pct;
    v = v >= 0 ? (v + 50) / 100 : (v - 50) / 100;
    if (v > INT32_MAX)
        return INT32_MAX;
    if (v < INT32_MIN)
        return INT32_MIN;
    return (int32_t)v;
}

void m3e_tokens_set_scale_pct(int32_t pct) {
    pct = pct < 85 ? 85 : pct > 135 ? 135 : pct;
    if (pct == s_scale_pct)
        return;
    s_scale_pct = pct;
    if (!s_style_ready)
        return;
    apply_metrics();
    lv_obj_report_style_change(NULL);
}

int32_t m3e_tokens_scale_pct(void) {
    return s_scale_pct;
}

static int32_t font_base_px(const lv_font_t *font) {
    for (int32_t i = 0; font && i < M3E_FONT_ENTRIES; i++)
        if (s_fonts[i].font == font)
            return s_fonts[i].px;
    return 0;
}

static const lv_font_t *font_nearest(int32_t px) {
    if (M3E_FONT_ENTRIES <= 0)
        return NULL;
    int32_t best = 0;
    int32_t best_dist = px - s_fonts[0].px;
    if (best_dist < 0)
        best_dist = -best_dist;
    for (int32_t i = 1; i < M3E_FONT_ENTRIES; i++) {
        int32_t dist = px - s_fonts[i].px;
        if (dist < 0)
            dist = -dist;
        int32_t better = dist < best_dist;
        best = better ? i : best;
        best_dist = better ? dist : best_dist;
    }
    return s_fonts[best].font;
}

static void build_palette(void) {
    m3e__palette_build(s_seed, s_mode == M3E_MODE_DARK, s_colors);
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
    int32_t base = font_base_px(font);
#if LV_FONT_UNSCII_16
    if (s_font_family == M3E_FONT_MONO && base > 0)
        return mono_font();
#endif
    return base > 0 ? font_nearest(m3e_scale_px(base)) : font;
}

static void apply_metrics(void) {
    int32_t pad = m3e_scale_px(12);
    int32_t radius = m3e_scale_px(12);
    for (int32_t i = 0; i < M3E_ROLE_COUNT; i++) {
        lv_style_set_radius(&s_bg[i], radius);
        lv_style_set_pad_all(&s_bg[i], pad);
        lv_style_set_radius(&s_outline[i], radius);
    }
    for (int32_t i = 0; i < M3E_TEXT_COUNT; i++) {
        const lv_font_t *base = font_nearest(s_default_px[i]);
        lv_style_set_text_font(&s_text[i], m3e_font_resolve(base));
    }
    for (int32_t i = 0; i < M3E_SHAPE_COUNT; i++)
        lv_style_set_radius(&s_shape[i], s_shape_px[i] == LV_RADIUS_CIRCLE
                                             ? s_shape_px[i]
                                             : m3e_scale_px(s_shape_px[i]));
}

void m3e_tokens_set_font_family(m3e_font_family_t family) {
    if (s_font_family == family)
        return;
    s_font_family = family == M3E_FONT_MONO ? M3E_FONT_MONO : M3E_FONT_SANS;
    if (!s_style_ready)
        return;
    apply_metrics();
    lv_obj_report_style_change(NULL);
}

m3e_font_family_t m3e_tokens_font_family(void) {
    return s_font_family;
}

static void init_styles(void) {
    for (int32_t i = 0; i < M3E_ROLE_COUNT; i++) {
        lv_style_init(&s_bg[i]);
        lv_style_set_bg_opa(&s_bg[i], LV_OPA_COVER);
        lv_style_set_bg_color(&s_bg[i], lv_color_hex(0xFFFFFF));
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
    }
    for (int32_t i = 0; i < M3E_TEXT_COUNT; i++) {
        lv_style_init(&s_text[i]);
        lv_style_set_text_color(&s_text[i], lv_color_hex(0x000000));
    }
    for (int32_t i = 0; i < M3E_SHAPE_COUNT; i++)
        lv_style_init(&s_shape[i]);
    apply_metrics();
    s_style_ready = true;
}

static void apply_styles(void) {
    for (int32_t i = 0; i < M3E_ROLE_COUNT; i++) {
        lv_color_t c = lv_color_hex(s_colors[i]);
        lv_style_set_bg_color(&s_bg[i], c);
        lv_style_set_bg_color(&s_fill[i], c);
        lv_style_set_text_color(&s_fg[i], c);
        lv_style_set_border_color(&s_outline[i], c);
    }
    lv_color_t surface_text = lv_color_hex(s_colors[M3E_ROLE_ON_SURFACE]);
    for (int32_t i = 0; i < M3E_TEXT_COUNT; i++)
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

#define ROLE_OK(r) ((unsigned)(r) < (unsigned)M3E_ROLE_COUNT)
#define SHAPE_OK(s) ((unsigned)(s) < (unsigned)M3E_SHAPE_COUNT)
#define TEXT_OK(t) ((unsigned)(t) < (unsigned)M3E_TEXT_COUNT)

uint32_t m3e_color_hex(m3e_role_t role) {
    return ROLE_OK(role) ? s_colors[role] : 0;
}

lv_color_t m3e_color(m3e_role_t role) {
    return lv_color_hex(m3e_color_hex(role));
}

double m3e_role_contrast(m3e_role_t fg, m3e_role_t bg) {
    return m3e__contrast(m3e_color_hex(fg), m3e_color_hex(bg));
}

const lv_style_t *m3e_bg_style(m3e_role_t role) {
    return ROLE_OK(role) ? &s_bg[role] : &s_bg[M3E_ROLE_SURFACE];
}

const lv_style_t *m3e_fg_style(m3e_role_t role) {
    return ROLE_OK(role) ? &s_fg[role] : &s_fg[M3E_ROLE_ON_SURFACE];
}

const lv_style_t *m3e_outline_style(m3e_role_t role) {
    return ROLE_OK(role) ? &s_outline[role] : &s_outline[M3E_ROLE_OUTLINE];
}

const lv_style_t *m3e_shape_style(m3e_shape_t shape) {
    return SHAPE_OK(shape) ? &s_shape[shape] : &s_shape[M3E_SHAPE_MD];
}

const lv_style_t *m3e_text_style(m3e_text_role_t role) {
    return TEXT_OK(role) ? &s_text[role] : &s_text[M3E_TEXT_BODY];
}

int32_t m3e_shape_radius(m3e_shape_t shape) {
    return SHAPE_OK(shape) ? s_shape_px[shape] == LV_RADIUS_CIRCLE ? s_shape_px[shape]
                                                                   : m3e_scale_px(s_shape_px[shape])
                           : m3e_scale_px(12);
}

int32_t m3e_space(int32_t units) {
    int64_t v = (int64_t)units * 4;
    if (v > INT32_MAX)
        v = INT32_MAX;
    if (v < INT32_MIN)
        v = INT32_MIN;
    return m3e_scale_px((int32_t)v);
}

bool m3e_tokens_compact(void) {
    if (s_compact >= 0)
        return s_compact == 1;
    lv_display_t *disp = lv_display_get_default();
    return disp && lv_display_get_vertical_resolution(disp) < 400;
}

void m3e_tokens_set_compact(bool compact) {
    s_compact = compact ? 1 : 0;
}

int32_t m3e_shape_card_radius(void) {
    return m3e_scale_px(m3e_tokens_compact() ? 12 : 16);
}

int32_t m3e_shape_modal_radius(void) {
    return m3e_scale_px(m3e_tokens_compact() ? 18 : 22);
}

void m3e_style_apply_fill(lv_obj_t *obj, m3e_role_t role) {
    if (obj)
        lv_obj_add_style(obj, ROLE_OK(role) ? &s_fill[role] : &s_fill[M3E_ROLE_SURFACE], 0);
}
