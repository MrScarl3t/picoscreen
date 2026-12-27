/*
 * Purpose: Implements the first-party palette, style, typography, motion, and factory bridge.
 * Ownership: Owns static token tables and bridge state; callers own objects and timers.
 * Threading: Single UI thread only.
 * Lifetime: Static storage; tracked timers are borrowed until untracked.
 * Related: ui/ps_ui_m3.h, ui/ps_ui_style.c, core/ps_ui_palette.h, third_party/m3_factory
 */
#include "ui/ps_ui_m3.h"

#include "core/ps_budget.h"
#include "core/ps_ui_palette.h"
#include "m3_dynamic_color_hct.h"
#include "m3_roboto_fonts.h"
#include "ui/ps_ui_symbol_fonts.h"

#include <math.h>
#include <string.h>

#define PS_UI_M3_MAX_TRACKED 12

typedef struct {
    lv_timer_t *timer;
    bool paused_by_bridge;
} ps_ui_m3_tracked_timer_t;

static const m3_corner_t s_corners[PS_UI_M3_SHAPE_COUNT] = {
    [PS_UI_M3_SHAPE_NONE] = M3_CORNER_NONE, [PS_UI_M3_SHAPE_XS] = M3_CORNER_4,
    [PS_UI_M3_SHAPE_SM] = M3_CORNER_8,      [PS_UI_M3_SHAPE_MD] = M3_CORNER_12,
    [PS_UI_M3_SHAPE_LG] = M3_CORNER_16,     [PS_UI_M3_SHAPE_XL] = M3_CORNER_20,
    [PS_UI_M3_SHAPE_XXL] = M3_CORNER_28,    [PS_UI_M3_SHAPE_FULL] = M3_CORNER_FULL,
};

static uint32_t s_colors[PS_UI_M3_ROLE_COUNT];
static lv_style_t s_bg[PS_UI_M3_ROLE_COUNT];
static lv_style_t s_fill[PS_UI_M3_ROLE_COUNT];
static lv_style_t s_fg[PS_UI_M3_ROLE_COUNT];
static lv_style_t s_outline[PS_UI_M3_ROLE_COUNT];
static lv_style_t s_text[PS_UI_M3_TEXT_COUNT];
static lv_style_t s_shape[PS_UI_M3_SHAPE_COUNT];
static uint32_t s_seed;
static ps_ui_m3_mode_t s_mode;
static ps_ui_m3_font_family_t s_font_family = PS_UI_M3_FONT_SANS;
static int32_t s_scale_pct = 100;
static bool s_style_ready;
static int8_t s_compact = -1;

static m3_context_t s_ctx;
static bool s_frozen;
static uint32_t s_generation;
static ps_ui_m3_tracked_timer_t s_tracked[PS_UI_M3_MAX_TRACKED];

static ps_ui_m3_motion_mode_t s_motion_mode = PS_UI_M3_MOTION_EXPRESSIVE;
static uint32_t s_motion_speed_percent = 100u;
static bool s_motion_decorations_paused;

static const m3_type_role_t s_type_roles[PS_UI_M3_TEXT_COUNT] = {
    [PS_UI_M3_TEXT_LABEL] = M3_LABEL_LARGE,  [PS_UI_M3_TEXT_BODY] = M3_BODY_LARGE,
    [PS_UI_M3_TEXT_TITLE] = M3_TITLE_LARGE,  [PS_UI_M3_TEXT_HEADLINE] = M3_HEADLINE_MEDIUM,
    [PS_UI_M3_TEXT_MICRO] = M3_LABEL_MEDIUM, [PS_UI_M3_TEXT_CAPTION] = M3_BODY_SMALL,
};

/* Roboto Regular sizes compiled with the large size tier opt-outs. */
static const int32_t s_font_px[] = {10, 12, 14, 16, 18, 20, 22, 24, 28, 30, 34, 36};
#define PS_UI_M3_FONT_ENTRIES ((int32_t)(sizeof(s_font_px) / sizeof(s_font_px[0])))

static lv_font_t s_wrapped_font[2][PS_UI_M3_FONT_ENTRIES];
static bool s_wrapped_ready;

static const lv_font_t *symbol_font_for_px(int32_t px) {
    switch (px) {
    case 10:
        return &ps_symbol_font_10;
    case 12:
        return &ps_symbol_font_12;
    case 14:
        return &ps_symbol_font_14;
    case 16:
        return &ps_symbol_font_16;
    case 18:
        return &ps_symbol_font_18;
    case 20:
        return &ps_symbol_font_20;
    case 22:
        return &ps_symbol_font_22;
    case 24:
        return &ps_symbol_font_24;
    case 28:
        return &ps_symbol_font_28;
    case 30:
        return &ps_symbol_font_30;
    case 34:
        return &ps_symbol_font_34;
    case 36:
        return &ps_symbol_font_36;
    default:
        return &ps_symbol_font_14;
    }
}

static void init_font_wrappers(void) {
    if (s_wrapped_ready)
        return;
    for (int32_t w = 0; w < 2; w++) {
        uint16_t weight = w == 0 ? 400 : 500;
        for (int32_t i = 0; i < PS_UI_M3_FONT_ENTRIES; i++) {
            const lv_font_t *raw = m3_roboto_font_nearest(s_font_px[i], weight);
            s_wrapped_font[w][i] = *raw;
            s_wrapped_font[w][i].fallback = symbol_font_for_px(s_font_px[i]);
        }
    }
    s_wrapped_ready = true;
}

static const lv_font_t *roboto_font_wrapped(int32_t target_px, uint16_t weight) {
    init_font_wrappers();
    const lv_font_t *raw = m3_roboto_font_nearest(target_px, weight);
    int32_t w = weight >= 500 ? 1 : 0;
    uint16_t match_weight = w == 0 ? 400 : 500;
    for (int32_t i = 0; i < PS_UI_M3_FONT_ENTRIES; i++) {
        if (m3_roboto_font_nearest(s_font_px[i], match_weight) == raw)
            return &s_wrapped_font[w][i];
    }
    return raw;
}

static void apply_metrics(void);
static const lv_font_t *tokens_font_resolve(const lv_font_t *font);

#define PS_UI_M3_ROLE_OK(r) ((unsigned)(r) < (unsigned)PS_UI_M3_ROLE_COUNT)
#define PS_UI_M3_SHAPE_OK(s) ((unsigned)(s) < (unsigned)PS_UI_M3_SHAPE_COUNT)
#define PS_UI_M3_TEXT_OK(t) ((unsigned)(t) < (unsigned)PS_UI_M3_TEXT_COUNT)

static ps_ui_m3_color_role_t map_role(ps_ui_m3_color_role_t role_id) {
    if (!PS_UI_M3_ROLE_OK(role_id))
        return PS_UI_M3_ROLE_SURFACE;
    return role_id;
}

static lv_color_t role_color(ps_ui_m3_color_role_t role_id) {
    return ps_ui_m3_color_from_rgb(s_colors[map_role(role_id)]);
}

static int32_t font_base_px(const lv_font_t *font) {
    if (!font)
        return 0;
    init_font_wrappers();
    for (int32_t w = 0; w < 2; w++) {
        for (int32_t i = 0; i < PS_UI_M3_FONT_ENTRIES; i++) {
            if (&s_wrapped_font[w][i] == font)
                return s_font_px[i];
        }
    }
    for (int32_t i = 0; i < PS_UI_M3_FONT_ENTRIES; i++) {
        if (m3_roboto_font_nearest(s_font_px[i], 400) == font)
            return s_font_px[i];
    }
    for (int32_t i = 0; i < PS_UI_M3_FONT_ENTRIES; i++) {
        if (m3_roboto_font_nearest(s_font_px[i], 500) == font)
            return s_font_px[i];
    }
    return 0;
}

static const lv_font_t *font_for_scaled_base(float size_sp, int32_t scale_pct, int32_t min_px) {
    m3_density_t density = {.font_scale = (float)scale_pct / 100.0F};
    /* Compare at hundredth-pixel precision to preserve the bitmap font midpoints. */
    int32_t target = m3_sp(density, size_sp * 100.0F);
    int32_t best = 0;
    for (int32_t i = 1; i < PS_UI_M3_FONT_ENTRIES; i++) {
        if (2 * target <= 100 * (s_font_px[best] + s_font_px[i]))
            break;
        best = i;
    }
    return roboto_font_wrapped(LV_MAX(min_px, s_font_px[best]), 400);
}

static const lv_font_t *family_font(const lv_font_t *font) {
    int32_t px = font_base_px(font);
    if (s_font_family != PS_UI_M3_FONT_MONO)
        return font;

#if LV_FONT_UNSCII_8
    static lv_font_t small;
    if (px >= 10 && px < 16) {
        small = lv_font_unscii_8;
        small.fallback = roboto_font_wrapped(10, 400);
        return &small;
    }
#endif
#if LV_FONT_UNSCII_16
    static lv_font_t regular;
    if (px == 16 || px == 18) {
        regular = lv_font_unscii_16;
        regular.fallback = roboto_font_wrapped(14, 400);
        return &regular;
    }
#endif
    return font;
}

static int32_t font_scale_pct(void) {
    return s_font_family == PS_UI_M3_FONT_COMPACT ? s_scale_pct * 85 / 100 : s_scale_pct;
}

static const lv_font_t *tokens_font_resolve(const lv_font_t *font) {
    int32_t base = font_base_px(font);
    if (base <= 0)
        return font;
    return family_font(font_for_scaled_base((float)base, font_scale_pct(), 0));
}

m3_density_t ps_ui_m3_layout_density(void) {
    return (m3_density_t){.dpi = 160.0F * (float)s_scale_pct / 100.0F, .font_scale = 1.0F};
}

int32_t ps_ui_m3_scale_px(int32_t px) {
    return m3_dp(ps_ui_m3_layout_density(), (float)px);
}

int32_t ps_ui_m3_tokens_scale_px(int32_t px) {
    return ps_ui_m3_scale_px(px);
}

int32_t ps_ui_m3_panel_dp(int32_t pixels) {
    if (pixels <= 0)
        return 0;
    m3_density_t inverse_density = {.dpi = 16000.0F / (float)s_scale_pct};
    return m3_dp(inverse_density, (float)pixels);
}

int32_t ps_ui_m3_tokens_panel_dp(int32_t pixels) {
    return ps_ui_m3_panel_dp(pixels);
}

void ps_ui_m3_tokens_set_scale_pct(int32_t pct) {
    pct = pct < 78 ? 78 : pct > 135 ? 135 : pct;
    if (pct == s_scale_pct)
        return;
    s_scale_pct = pct;
    if (!s_style_ready)
        return;
    apply_metrics();
    lv_obj_report_style_change(NULL);
}

int32_t ps_ui_m3_tokens_scale_pct(void) {
    return s_scale_pct;
}

static void update_colors(lv_color_t inverse_primary);

static uint32_t hct_rgb(m3_hct_palette_t palette, double tone) {
    lv_color_t color = m3_hct_palette_tone(palette, tone);
    return ps_ui_color_rgb_u32(color.red, color.green, color.blue);
}

static void build_palette(void) {
    bool dark = s_mode == PS_UI_M3_MODE_DARK;
    m3_hct_palette_t primary = m3_hct_palette_from_seed(ps_ui_m3_color_from_rgb(s_seed));
    m3_hct_palette_t secondary = {primary.hue, fmin(primary.chroma, 20.0)};
    m3_hct_palette_t tertiary = {primary.hue + 60.0, fmin(primary.chroma, 32.0)};
    m3_hct_palette_t neutral = {primary.hue, fmin(primary.chroma, 6.0)};
    m3_hct_palette_t neutral_variant = {primary.hue, fmin(primary.chroma, 12.0)};
    m3_hct_palette_t error = {25.0, 70.0};
    m3_hct_palette_t warning = {70.0, 50.0};
    m3_hct_palette_t success = {145.0, 48.0};

#define ACCENT(ROLE, palette)                                                          \
    s_colors[PS_UI_M3_ROLE_##ROLE] = hct_rgb(palette, dark ? 80.0 : 40.0);             \
    s_colors[PS_UI_M3_ROLE_ON_##ROLE] = hct_rgb(palette, dark ? 20.0 : 100.0);         \
    s_colors[PS_UI_M3_ROLE_##ROLE##_CONTAINER] = hct_rgb(palette, dark ? 30.0 : 90.0); \
    s_colors[PS_UI_M3_ROLE_ON_##ROLE##_CONTAINER] = hct_rgb(palette, dark ? 90.0 : 10.0)
    ACCENT(PRIMARY, primary);
    ACCENT(SECONDARY, secondary);
    ACCENT(TERTIARY, tertiary);
    ACCENT(ERROR, error);
#undef ACCENT

    uint32_t surface = hct_rgb(neutral, dark ? 6.0 : 98.0);
    s_colors[PS_UI_M3_ROLE_SURFACE] = surface;
    s_colors[PS_UI_M3_ROLE_SURFACE_LOW] = hct_rgb(neutral, dark ? 10.0 : 96.0);
    s_colors[PS_UI_M3_ROLE_SURFACE_CONTAINER] = hct_rgb(neutral, dark ? 12.0 : 94.0);
    s_colors[PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH] = hct_rgb(neutral, dark ? 17.0 : 92.0);
    s_colors[PS_UI_M3_ROLE_ON_SURFACE] =
        ps_ui_color_ensure_contrast(hct_rgb(neutral, dark ? 90.0 : 10.0), surface, 4.5);
    s_colors[PS_UI_M3_ROLE_ON_SURFACE_VARIANT] =
        ps_ui_color_ensure_contrast(hct_rgb(neutral_variant, dark ? 80.0 : 30.0), surface, 4.5);
    s_colors[PS_UI_M3_ROLE_OUTLINE] =
        ps_ui_color_ensure_contrast(hct_rgb(neutral_variant, dark ? 60.0 : 50.0), surface, 3.0);
    s_colors[PS_UI_M3_ROLE_OUTLINE_VARIANT] = hct_rgb(neutral_variant, dark ? 30.0 : 80.0);

    s_colors[PS_UI_M3_ROLE_WARNING] = hct_rgb(warning, dark ? 80.0 : 40.0);
    s_colors[PS_UI_M3_ROLE_ON_WARNING] = ps_ui_color_best_on(s_colors[PS_UI_M3_ROLE_WARNING]);
    s_colors[PS_UI_M3_ROLE_SUCCESS] = hct_rgb(success, dark ? 65.0 : 40.0);
    s_colors[PS_UI_M3_ROLE_ON_SUCCESS] = ps_ui_color_best_on(s_colors[PS_UI_M3_ROLE_SUCCESS]);
    s_colors[PS_UI_M3_ROLE_SHADOW] = 0;
    s_colors[PS_UI_M3_ROLE_SCRIM] = 0;

    update_colors(m3_hct_palette_tone(primary, dark ? 40.0 : 80.0));
}

static void apply_metrics(void) {
    int32_t pad = ps_ui_m3_scale_px(12);
    int32_t radius = ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_MD);
    for (int32_t i = 0; i < PS_UI_M3_ROLE_COUNT; i++) {
        lv_style_set_radius(&s_bg[i], radius);
        lv_style_set_pad_all(&s_bg[i], pad);
        lv_style_set_radius(&s_outline[i], radius);
    }
    for (int32_t i = 0; i < PS_UI_M3_TEXT_COUNT; i++) {
        m3_type_t type = m3_type(s_type_roles[i], false);
        const lv_font_t *font = font_for_scaled_base(type.size, font_scale_pct(), 12);
        /* Small chip labels keep the 12 px floor in mono mode as well. */
        lv_style_set_text_font(&s_text[i], i == PS_UI_M3_TEXT_MICRO ? font : family_font(font));
    }
    for (int32_t i = 0; i < PS_UI_M3_SHAPE_COUNT; i++)
        lv_style_set_radius(&s_shape[i], ps_ui_m3_shape_radius((ps_ui_m3_shape_t)i));
}

void ps_ui_m3_tokens_set_font_family(ps_ui_m3_font_family_t family) {
    if (family != PS_UI_M3_FONT_MONO && family != PS_UI_M3_FONT_COMPACT)
        family = PS_UI_M3_FONT_SANS;
    if (s_font_family == family)
        return;
    s_font_family = family;
    if (!s_style_ready)
        return;
    apply_metrics();
    lv_obj_report_style_change(NULL);
}

ps_ui_m3_font_family_t ps_ui_m3_tokens_font_family(void) {
    return s_font_family;
}

static void init_styles(void) {
    lv_color_t white = lv_color_make(255, 255, 255);
    lv_color_t black = lv_color_make(0, 0, 0);
    for (int32_t i = 0; i < PS_UI_M3_ROLE_COUNT; i++) {
        lv_style_init(&s_bg[i]);
        lv_style_set_bg_opa(&s_bg[i], LV_OPA_COVER);
        lv_style_set_bg_color(&s_bg[i], white);
        lv_style_set_border_width(&s_bg[i], 0);

        lv_style_init(&s_fill[i]);
        lv_style_set_bg_opa(&s_fill[i], LV_OPA_COVER);
        lv_style_set_bg_color(&s_fill[i], white);

        lv_style_init(&s_fg[i]);
        lv_style_set_text_color(&s_fg[i], black);

        lv_style_init(&s_outline[i]);
        lv_style_set_border_width(&s_outline[i], 1);
        lv_style_set_border_opa(&s_outline[i], LV_OPA_COVER);
        lv_style_set_border_color(&s_outline[i], black);
    }
    for (int32_t i = 0; i < PS_UI_M3_TEXT_COUNT; i++) {
        lv_style_init(&s_text[i]);
        lv_style_set_text_color(&s_text[i], black);
    }
    for (int32_t i = 0; i < PS_UI_M3_SHAPE_COUNT; i++)
        lv_style_init(&s_shape[i]);
    apply_metrics();
    s_style_ready = true;
}

static void apply_styles(void) {
    for (int32_t i = 0; i < PS_UI_M3_ROLE_COUNT; i++) {
        lv_color_t c = ps_ui_m3_color_from_rgb(s_colors[i]);
        lv_style_set_bg_color(&s_bg[i], c);
        lv_style_set_bg_color(&s_fill[i], c);
        lv_style_set_text_color(&s_fg[i], c);
        lv_style_set_border_color(&s_outline[i], c);
    }
    lv_color_t surface_text = ps_ui_m3_color_from_rgb(s_colors[PS_UI_M3_ROLE_ON_SURFACE]);
    for (int32_t i = 0; i < PS_UI_M3_TEXT_COUNT; i++)
        lv_style_set_text_color(&s_text[i], surface_text);
    lv_obj_report_style_change(NULL);
}

void ps_ui_m3_tokens_init(uint32_t seed_rgb, ps_ui_m3_mode_t mode) {
    bool palette_changed = !s_style_ready || seed_rgb != s_seed || mode != s_mode;
    s_seed = seed_rgb;
    s_mode = mode;
    if (!s_style_ready)
        init_styles();
    if (palette_changed)
        build_palette();
    apply_styles();
}

void ps_ui_m3_tokens_retheme(uint32_t seed_rgb, ps_ui_m3_mode_t mode) {
    ps_ui_m3_tokens_init(seed_rgb, mode);
}

void ps_ui_m3_tokens_set_seed(uint32_t seed_rgb) {
    ps_ui_m3_tokens_init(seed_rgb, s_mode);
}

void ps_ui_m3_tokens_set_mode(ps_ui_m3_mode_t mode) {
    ps_ui_m3_tokens_init(s_seed, mode);
}

uint32_t ps_ui_m3_tokens_seed(void) {
    return s_seed;
}

ps_ui_m3_mode_t ps_ui_m3_tokens_mode(void) {
    return s_mode;
}

ps_ui_m3_mode_t ps_ui_m3_mode(void) {
    return s_mode;
}

uint32_t ps_ui_m3_tokens_color_hex(ps_ui_m3_color_role_t role) {
    return PS_UI_M3_ROLE_OK(role) ? s_colors[role] : 0;
}

uint32_t ps_ui_m3_color_hex(ps_ui_m3_color_role_t role) {
    return ps_ui_m3_tokens_color_hex(role);
}

lv_color_t ps_ui_m3_tokens_color(ps_ui_m3_color_role_t role) {
    return lv_color_make((uint8_t)((ps_ui_m3_tokens_color_hex(role) >> 16) & 0xFFu),
                         (uint8_t)((ps_ui_m3_tokens_color_hex(role) >> 8) & 0xFFu),
                         (uint8_t)(ps_ui_m3_tokens_color_hex(role) & 0xFFu));
}

double ps_ui_m3_tokens_role_contrast(ps_ui_m3_color_role_t fg, ps_ui_m3_color_role_t bg) {
    return ps_ui_color_contrast(ps_ui_m3_tokens_color_hex(fg), ps_ui_m3_tokens_color_hex(bg));
}

double ps_ui_m3_role_contrast(ps_ui_m3_color_role_t fg, ps_ui_m3_color_role_t bg) {
    return ps_ui_m3_tokens_role_contrast(fg, bg);
}

uint32_t ps_ui_m3_tokens_hsl_to_rgb(double hue_deg, double sat_pct, double light_pct) {
    return ps_ui_palette_hsl_to_rgb(hue_deg, sat_pct, light_pct);
}

uint32_t ps_ui_m3_hsl_to_rgb(double hue_deg, double sat_pct, double light_pct) {
    return ps_ui_palette_hsl_to_rgb(hue_deg, sat_pct, light_pct);
}

const lv_style_t *ps_ui_m3_tokens_bg_style(ps_ui_m3_color_role_t role) {
    return PS_UI_M3_ROLE_OK(role) ? &s_bg[role] : &s_bg[PS_UI_M3_ROLE_SURFACE];
}

const lv_style_t *ps_ui_m3_tokens_fg_style(ps_ui_m3_color_role_t role) {
    return PS_UI_M3_ROLE_OK(role) ? &s_fg[role] : &s_fg[PS_UI_M3_ROLE_ON_SURFACE];
}

const lv_style_t *ps_ui_m3_tokens_outline_style(ps_ui_m3_color_role_t role) {
    return PS_UI_M3_ROLE_OK(role) ? &s_outline[role] : &s_outline[PS_UI_M3_ROLE_OUTLINE];
}

const lv_style_t *ps_ui_m3_tokens_shape_style(ps_ui_m3_shape_t shape) {
    return PS_UI_M3_SHAPE_OK(shape) ? &s_shape[shape] : &s_shape[PS_UI_M3_SHAPE_MD];
}

const lv_style_t *ps_ui_m3_tokens_text_style(ps_ui_m3_text_role_t role) {
    return PS_UI_M3_TEXT_OK(role) ? &s_text[role] : &s_text[PS_UI_M3_TEXT_BODY];
}

const lv_style_t *ps_ui_m3_bg_style(ps_ui_m3_color_role_t role) {
    return ps_ui_m3_tokens_bg_style(role);
}

const lv_style_t *ps_ui_m3_fg_style(ps_ui_m3_color_role_t role) {
    return ps_ui_m3_tokens_fg_style(role);
}

const lv_style_t *ps_ui_m3_outline_style(ps_ui_m3_color_role_t role) {
    return ps_ui_m3_tokens_outline_style(role);
}

const lv_style_t *ps_ui_m3_shape_style(ps_ui_m3_shape_t shape) {
    return ps_ui_m3_tokens_shape_style(shape);
}

const lv_style_t *ps_ui_m3_text_style(ps_ui_m3_text_role_t role) {
    return ps_ui_m3_tokens_text_style(role);
}

int32_t ps_ui_m3_shape_radius(ps_ui_m3_shape_t shape) {
    m3_corner_t corner = s_corners[PS_UI_M3_SHAPE_OK(shape) ? shape : PS_UI_M3_SHAPE_MD];
    /* LVGL resolves the full radius against the object's short edge at draw time. */
    if (corner == M3_CORNER_FULL)
        return LV_RADIUS_CIRCLE;
    return m3_dp(ps_ui_m3_layout_density(), m3_corner_dp(corner, 0.0F));
}

int32_t ps_ui_m3_space(int32_t units) {
    int64_t v = (int64_t)units * 4;
    if (v > INT32_MAX)
        v = INT32_MAX;
    if (v < INT32_MIN)
        v = INT32_MIN;
    return ps_ui_m3_scale_px((int32_t)v);
}

bool ps_ui_m3_tokens_compact(void) {
    if (s_compact >= 0)
        return s_compact == 1;
    lv_display_t *disp = lv_display_get_default();
    return disp && ps_ui_m3_panel_dp(lv_display_get_vertical_resolution(disp)) < 400;
}

bool ps_ui_m3_compact(void) {
    return ps_ui_m3_tokens_compact();
}

void ps_ui_m3_tokens_set_compact(bool compact) {
    s_compact = compact ? 1 : 0;
}

int32_t ps_ui_m3_shape_card_radius(void) {
    return ps_ui_m3_shape_radius(ps_ui_m3_tokens_compact() ? PS_UI_M3_SHAPE_MD : PS_UI_M3_SHAPE_LG);
}

int32_t ps_ui_m3_shape_modal_radius(void) {
    return ps_ui_m3_shape_radius(ps_ui_m3_tokens_compact() ? PS_UI_M3_SHAPE_LG : PS_UI_M3_SHAPE_XL);
}

int32_t ps_ui_m3_tokens_shape_card_radius(void) {
    return ps_ui_m3_shape_card_radius();
}

int32_t ps_ui_m3_tokens_shape_modal_radius(void) {
    return ps_ui_m3_shape_modal_radius();
}

void ps_ui_m3_style_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    if (obj)
        lv_obj_add_style(
            obj, PS_UI_M3_ROLE_OK(role) ? &s_fill[role] : &s_fill[PS_UI_M3_ROLE_SURFACE], 0);
}

void ps_ui_m3_style_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    if (!obj)
        return;
    for (int i = 0; i < PS_UI_M3_ROLE_COUNT; i++)
        lv_obj_remove_style(obj, &s_bg[i], 0);
    lv_obj_add_style(obj, ps_ui_m3_tokens_bg_style(role), 0);
}

void ps_ui_m3_style_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    if (!obj)
        return;
    for (int i = 0; i < PS_UI_M3_ROLE_COUNT; i++)
        lv_obj_remove_style(obj, &s_fg[i], 0);
    lv_obj_add_style(obj, ps_ui_m3_tokens_fg_style(role), 0);
}

void ps_ui_m3_style_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    if (!obj)
        return;
    for (int i = 0; i < PS_UI_M3_ROLE_COUNT; i++)
        lv_obj_remove_style(obj, &s_outline[i], 0);
    lv_obj_add_style(obj, ps_ui_m3_tokens_outline_style(role), 0);
}

void ps_ui_m3_style_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape) {
    if (obj)
        lv_obj_add_style(obj, ps_ui_m3_tokens_shape_style(shape), 0);
}

void ps_ui_m3_style_apply_text(lv_obj_t *obj, ps_ui_m3_text_role_t text_role,
                               ps_ui_m3_color_role_t color_role) {
    if (!obj)
        return;
    lv_obj_add_style(obj, ps_ui_m3_tokens_text_style(text_role), 0);
    lv_obj_add_style(obj, ps_ui_m3_tokens_fg_style(color_role), 0);
}

void ps_ui_m3_tokens_style_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_bg(obj, role);
}

void ps_ui_m3_tokens_style_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_fill(obj, role);
}

void ps_ui_m3_tokens_style_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_fg(obj, role);
}

void ps_ui_m3_tokens_style_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_outline(obj, role);
}

void ps_ui_m3_tokens_style_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape) {
    ps_ui_m3_style_apply_shape(obj, shape);
}

void ps_ui_m3_tokens_style_apply_text(lv_obj_t *obj, ps_ui_m3_text_role_t text_role,
                                      ps_ui_m3_color_role_t color_role) {
    ps_ui_m3_style_apply_text(obj, text_role, color_role);
}

void ps_ui_m3_tokens_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_bg(obj, role);
}

void ps_ui_m3_tokens_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_fill(obj, role);
}

void ps_ui_m3_tokens_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_fg(obj, role);
}

void ps_ui_m3_tokens_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_outline(obj, role);
}

void ps_ui_m3_tokens_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape) {
    ps_ui_m3_style_apply_shape(obj, shape);
}

lv_obj_t *ps_ui_m3_label_create(lv_obj_t *parent, const char *text, ps_ui_m3_text_role_t text_role,
                                ps_ui_m3_color_role_t color_role) {
    lv_obj_t *label = lv_label_create(parent);
    if (!label)
        return NULL;
    ps_ui_m3_style_apply_text(label, text_role, color_role);
    lv_label_set_text(label, text ? text : "");
    return label;
}

lv_obj_t *ps_ui_m3_tokens_label_create(lv_obj_t *parent, const char *text,
                                       ps_ui_m3_text_role_t text_role,
                                       ps_ui_m3_color_role_t color_role) {
    return ps_ui_m3_label_create(parent, text, text_role, color_role);
}

lv_obj_t *ps_ui_m3_rainbow_pill_create(lv_obj_t *parent, int32_t width, int32_t height) {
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
    ps_ui_m3_num(pill, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(pill, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_RIGHT, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_BOTTOM, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_ROW, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_COLUMN, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
    ps_ui_m3_num(pill, LV_STYLE_CLIP_CORNER, 1, 0);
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
        ps_ui_m3_num(band, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
        ps_ui_m3_color(band, LV_STYLE_BG_COLOR,
                       lv_color_make(bands[i][0], bands[i][1], bands[i][2]), 0);
        ps_ui_m3_num(band, LV_STYLE_BG_GRAD_OPA, LV_OPA_TRANSP, 0);
        ps_ui_m3_num(band, LV_STYLE_BORDER_WIDTH, 0, 0);
        ps_ui_m3_num(band, LV_STYLE_OUTLINE_WIDTH, 0, 0);
        ps_ui_m3_num(band, LV_STYLE_SHADOW_WIDTH, 0, 0);
        ps_ui_m3_num(band, LV_STYLE_PAD_LEFT, 0, 0);
        ps_ui_m3_num(band, LV_STYLE_PAD_RIGHT, 0, 0);
        ps_ui_m3_num(band, LV_STYLE_PAD_TOP, 0, 0);
        ps_ui_m3_num(band, LV_STYLE_PAD_BOTTOM, 0, 0);
        ps_ui_m3_num(band, LV_STYLE_RADIUS, 0, 0);
    }
    return pill;
}

lv_obj_t *ps_ui_m3_tokens_rainbow_pill_create(lv_obj_t *parent, int32_t width, int32_t height) {
    return ps_ui_m3_rainbow_pill_create(parent, width, height);
}

/* Motion solver and policy. */
static double motion_progress(const lv_anim_t *a) {
    if (a->duration <= 0)
        return 1.0;
    return (double)LV_CLAMP(0, a->act_time, a->duration) / a->duration;
}

static int32_t motion_interpolate(const lv_anim_t *a, double fraction) {
    return (int32_t)llround(a->start_value + ((double)a->end_value - a->start_value) * fraction);
}

static int32_t path_linear(const lv_anim_t *a) {
    return motion_interpolate(a, motion_progress(a));
}

static int32_t path_spatial(const lv_anim_t *a) {
    const double wn = 14.0, zeta = 0.72;
    const double sigma = zeta * wn;
    const double wd = wn * sqrt(1.0 - zeta * zeta);
    const double crossing = (3.141592653589793 - atan(wd / sigma)) / wd;
    const double fraction = motion_progress(a);
    if (fraction >= 1.0)
        return a->end_value;
    const double t = fraction * crossing;
    double y = 1.0 - exp(-sigma * t) * (cos(wd * t) + (sigma / wd) * sin(wd * t));
    return motion_interpolate(a, y);
}

static int32_t path_effects(const lv_anim_t *a) {
    const double t = motion_progress(a);
    const double wn = 12.0;
    const double endpoint = 1.0 - exp(-wn) * (1.0 + wn);
    return motion_interpolate(a, (1.0 - exp(-wn * t) * (1.0 + wn * t)) / endpoint);
}

/* Suspends upstream spring integration and ripples during reduced-motion states. */
static bool motion_should_suspend(void) {
    const ps_tier_budget *tier = ps_tier_current();
    if (s_frozen || (tier && tier->tier <= PS_TIER_ECO))
        return true;
    return s_motion_mode == PS_UI_M3_MOTION_OFF;
}

static bool sync_motion_suspend(void) {
    bool suspended = motion_should_suspend();
    bool changed = suspended != m3_motion_is_suspended();
    m3_motion_set_suspended(suspended);
    return changed;
}

static void notify_indicator_motion(void) {
    if (!lv_is_initialized())
        return;
    for (lv_display_t *display = lv_display_get_next(NULL); display;
         display = lv_display_get_next(display))
        lv_display_send_event(display, LV_EVENT_REFRESH, NULL);
}

void ps_ui_m3_motion_set_mode(ps_ui_m3_motion_mode_t mode) {
    bool changed = s_motion_mode != mode;
    s_motion_mode = mode;
    if (sync_motion_suspend() || changed)
        notify_indicator_motion();
}

ps_ui_m3_motion_mode_t ps_ui_m3_motion_mode(void) {
    return s_motion_mode;
}

bool ps_ui_m3_motion_suspended(void) {
    return m3_motion_is_suspended();
}

void ps_ui_m3_motion_set_decorations_paused(bool paused) {
    if (s_motion_decorations_paused == paused)
        return;
    s_motion_decorations_paused = paused;
    notify_indicator_motion();
}

bool ps_ui_m3_motion_decorations_enabled(void) {
    return s_motion_mode == PS_UI_M3_MOTION_EXPRESSIVE && !s_motion_decorations_paused;
}

void ps_ui_m3_motion_set_speed(uint32_t percent) {
    if (percent < 50u)
        percent = 50u;
    if (percent > 200u)
        percent = 200u;
    s_motion_speed_percent = percent;
}

int32_t ps_ui_m3_motion_get_speed(void) {
    return (int32_t)s_motion_speed_percent;
}

lv_anim_path_cb_t ps_ui_m3_motion_path(ps_ui_m3_spring_kind_t spring) {
    if (s_motion_mode == PS_UI_M3_MOTION_OFF)
        return path_linear;
    if (s_motion_mode == PS_UI_M3_MOTION_ESSENTIAL || spring == PS_UI_M3_SPRING_EFFECTS)
        return path_effects;
    return path_spatial;
}

uint32_t ps_ui_m3_motion_duration(ps_ui_m3_spring_kind_t spring, uint32_t base_ms) {
    uint64_t scaled;
    if (s_motion_mode == PS_UI_M3_MOTION_OFF)
        return 0;
    scaled = s_motion_mode == PS_UI_M3_MOTION_ESSENTIAL
                 ? (uint64_t)base_ms * 3U / 4U
                 : (spring == PS_UI_M3_SPRING_SPATIAL ? (uint64_t)base_ms * 11U / 10U
                                                      : (uint64_t)base_ms);
    scaled = scaled * 100u / (uint64_t)s_motion_speed_percent;
    if (scaled == 0 && base_ms > 0)
        scaled = 1;
    return scaled > UINT32_MAX ? UINT32_MAX : (uint32_t)scaled;
}

static void update_colors(lv_color_t inverse_primary) {
    m3_colors_t *c = &s_ctx.colors;
    c->primary = role_color(PS_UI_M3_ROLE_PRIMARY);
    c->on_primary = role_color(PS_UI_M3_ROLE_ON_PRIMARY);
    c->primary_container = role_color(PS_UI_M3_ROLE_PRIMARY_CONTAINER);
    c->on_primary_container = role_color(PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
    c->secondary = role_color(PS_UI_M3_ROLE_SECONDARY);
    c->on_secondary = role_color(PS_UI_M3_ROLE_ON_SECONDARY);
    c->secondary_container = role_color(PS_UI_M3_ROLE_SECONDARY_CONTAINER);
    c->on_secondary_container = role_color(PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
    c->tertiary = role_color(PS_UI_M3_ROLE_TERTIARY);
    c->on_tertiary = role_color(PS_UI_M3_ROLE_ON_TERTIARY);
    c->tertiary_container = role_color(PS_UI_M3_ROLE_TERTIARY_CONTAINER);
    c->on_tertiary_container = role_color(PS_UI_M3_ROLE_ON_TERTIARY_CONTAINER);
    c->error = role_color(PS_UI_M3_ROLE_ERROR);
    c->on_error = role_color(PS_UI_M3_ROLE_ON_ERROR);
    c->error_container = role_color(PS_UI_M3_ROLE_ERROR_CONTAINER);
    c->on_error_container = role_color(PS_UI_M3_ROLE_ON_ERROR_CONTAINER);
    c->surface = role_color(PS_UI_M3_ROLE_SURFACE);
    c->on_surface = role_color(PS_UI_M3_ROLE_ON_SURFACE);
    c->surface_variant = role_color(PS_UI_M3_ROLE_SURFACE_CONTAINER);
    c->on_surface_variant = role_color(PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    c->surface_bright = role_color(PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
    c->surface_dim = role_color(PS_UI_M3_ROLE_SURFACE_LOW);
    c->surface_tint = role_color(PS_UI_M3_ROLE_PRIMARY);
    c->surface_container_lowest = role_color(PS_UI_M3_ROLE_SURFACE_LOW);
    c->surface_container_low = role_color(PS_UI_M3_ROLE_SURFACE_LOW);
    c->surface_container = role_color(PS_UI_M3_ROLE_SURFACE_CONTAINER);
    c->surface_container_high = role_color(PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
    c->surface_container_highest = role_color(PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
    c->inverse_surface = role_color(PS_UI_M3_ROLE_ON_SURFACE);
    c->inverse_on_surface = role_color(PS_UI_M3_ROLE_SURFACE);
    c->inverse_primary = inverse_primary;
    c->outline = role_color(PS_UI_M3_ROLE_OUTLINE);
    c->outline_variant = role_color(PS_UI_M3_ROLE_OUTLINE_VARIANT);
    c->scrim = role_color(PS_UI_M3_ROLE_SCRIM);
    c->shadow = role_color(PS_UI_M3_ROLE_SHADOW);
    c->primary_fixed = role_color(PS_UI_M3_ROLE_PRIMARY);
    c->primary_fixed_dim = role_color(PS_UI_M3_ROLE_PRIMARY);
    c->on_primary_fixed = role_color(PS_UI_M3_ROLE_ON_PRIMARY);
    c->on_primary_fixed_variant = role_color(PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
    c->secondary_fixed = role_color(PS_UI_M3_ROLE_SECONDARY);
    c->secondary_fixed_dim = role_color(PS_UI_M3_ROLE_SECONDARY);
    c->on_secondary_fixed = role_color(PS_UI_M3_ROLE_ON_SECONDARY);
    c->on_secondary_fixed_variant = role_color(PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
    c->tertiary_fixed = role_color(PS_UI_M3_ROLE_TERTIARY);
    c->tertiary_fixed_dim = role_color(PS_UI_M3_ROLE_TERTIARY);
    c->on_tertiary_fixed = role_color(PS_UI_M3_ROLE_ON_TERTIARY);
    c->on_tertiary_fixed_variant = role_color(PS_UI_M3_ROLE_ON_TERTIARY_CONTAINER);
}

static m3_motion_t resolve_motion(void) {
    const ps_tier_budget *tier = ps_tier_current();
    if (s_frozen || (tier && tier->tier <= PS_TIER_ECO))
        return M3_REDUCED;
    switch (ps_ui_m3_motion_mode()) {
    case PS_UI_M3_MOTION_OFF:
        return M3_REDUCED;
    case PS_UI_M3_MOTION_ESSENTIAL:
        return M3_STANDARD;
    default:
        return M3_EXPRESSIVE;
    }
}

void ps_ui_m3_update(void) {
    m3_motion_t motion = resolve_motion();
    bool changed = s_ctx.motion != motion;
    s_ctx.density.dpi = 160.0f;
    s_ctx.density.font_scale = (float)ps_ui_m3_tokens_scale_pct() / 100.0f;
    s_ctx.motion = motion;
    s_generation++;
    if (sync_motion_suspend() || changed)
        notify_indicator_motion();
}

const m3_context_t *ps_ui_m3_context(void) {
    return &s_ctx;
}

void ps_ui_m3_init(lv_display_t *display) {
    if (display) {
        m3_theme_install_preserve(display);
        lv_obj_t *screen = lv_display_get_screen_active(display);
        if (screen)
            ps_ui_m3_ptr(screen, LV_STYLE_TEXT_FONT, roboto_font_wrapped(14, 400), 0);
    }
    ps_ui_m3_update();
}

void ps_ui_m3_set_frozen(bool frozen) {
    if (s_frozen == frozen) {
        ps_ui_m3_update();
        return;
    }
    s_frozen = frozen;
    for (size_t i = 0; i < PS_UI_M3_MAX_TRACKED; i++) {
        ps_ui_m3_tracked_timer_t *entry = &s_tracked[i];
        if (!entry->timer)
            continue;
        if (frozen) {
            lv_timer_pause(entry->timer);
            entry->paused_by_bridge = true;
        } else if (entry->paused_by_bridge) {
            lv_timer_resume(entry->timer);
            entry->paused_by_bridge = false;
        }
    }
    ps_ui_m3_update();
}

bool ps_ui_m3_frozen(void) {
    return s_frozen;
}

void ps_ui_m3_track_timer(lv_timer_t *timer) {
    if (!timer)
        return;
    for (size_t i = 0; i < PS_UI_M3_MAX_TRACKED; i++) {
        if (s_tracked[i].timer == timer)
            return;
    }
    for (size_t i = 0; i < PS_UI_M3_MAX_TRACKED; i++) {
        if (!s_tracked[i].timer) {
            s_tracked[i].timer = timer;
            s_tracked[i].paused_by_bridge = false;
            if (s_frozen) {
                lv_timer_pause(timer);
                s_tracked[i].paused_by_bridge = true;
            }
            return;
        }
    }
}

void ps_ui_m3_untrack_timer(lv_timer_t *timer) {
    if (!timer)
        return;
    for (size_t i = 0; i < PS_UI_M3_MAX_TRACKED; i++) {
        if (s_tracked[i].timer == timer) {
            s_tracked[i].timer = NULL;
            s_tracked[i].paused_by_bridge = false;
        }
    }
}

const lv_font_t *ps_ui_m3_font_px(int32_t px, uint16_t weight) {
    int32_t target = ps_ui_m3_scale_px(px);
    if (ps_ui_m3_tokens_font_family() == PS_UI_M3_FONT_COMPACT)
        target = (target * 85 + 50) / 100;
    int32_t max_px = weight >= 500 ? 28 : 36;
    if (target < 10)
        target = 10;
    if (target > max_px)
        target = max_px;
    return roboto_font_wrapped(target, weight);
}

const lv_font_t *ps_ui_m3_font_base(int32_t px) {
    if (px < 10)
        px = 10;
    if (px > 36)
        px = 36;
    return roboto_font_wrapped(px, 400);
}

const lv_font_t *ps_ui_m3_font_resolve(const lv_font_t *legacy) {
    if (!legacy)
        return NULL;
    int32_t px = font_base_px(legacy);
    if (px <= 0 || ps_ui_m3_tokens_font_family() == PS_UI_M3_FONT_MONO)
        return tokens_font_resolve(legacy);
    return ps_ui_m3_font_px(px, 400);
}

const lv_font_t *ps_ui_m3_tokens_font_resolve(const lv_font_t *font) {
    return tokens_font_resolve(font);
}

lv_obj_t *ps_ui_m3_symbol(lv_obj_t *parent, m3_material_symbol_t glyph, float slot_dp,
                          float live_dp, ps_ui_m3_color_role_t role) {
    if (!parent)
        return NULL;
    lv_obj_t *image = lv_image_create(parent);
    if (!image)
        return NULL;
    float live = live_dp > 0.0f ? live_dp : (slot_dp > 0.0f ? slot_dp : 20.0f);
    if (!m3_material_symbol_apply_sized(image, glyph, s_ctx.density, role_color(role), live)) {
        lv_obj_delete(image);
        return NULL;
    }
    if (slot_dp > 0.0f && m3_dp(s_ctx.density, slot_dp) > m3_dp(s_ctx.density, live))
        lv_obj_center(image);
    return image;
}

void ps_ui_m3_num(lv_obj_t *obj, lv_style_prop_t prop, int32_t value, lv_style_selector_t sel) {
    if (!obj)
        return;
    lv_obj_set_local_style_prop(obj, prop, (lv_style_value_t){.num = value}, sel);
}

void ps_ui_m3_ptr(lv_obj_t *obj, lv_style_prop_t prop, const void *value, lv_style_selector_t sel) {
    if (!obj)
        return;
    lv_obj_set_local_style_prop(obj, prop, (lv_style_value_t){.ptr = value}, sel);
}

void ps_ui_m3_color(lv_obj_t *obj, lv_style_prop_t prop, lv_color_t value,
                    lv_style_selector_t sel) {
    if (!obj)
        return;
    lv_obj_set_local_style_prop(obj, prop, (lv_style_value_t){.color = value}, sel);
}

void ps_ui_m3_role(lv_obj_t *obj, lv_style_prop_t prop, ps_ui_m3_color_role_t role,
                   lv_style_selector_t sel) {
    ps_ui_m3_color(obj, prop, role_color(role), sel);
}

void ps_ui_m3_rgb(lv_obj_t *obj, lv_style_prop_t prop, uint32_t rgb, lv_style_selector_t sel) {
    ps_ui_m3_color(obj, prop, ps_ui_m3_color_from_rgb(rgb), sel);
}

lv_color_t ps_ui_m3_color_from_rgb(uint32_t rgb) {
    return lv_color_make((uint8_t)((rgb >> 16) & 0xFFu), (uint8_t)((rgb >> 8) & 0xFFu),
                         (uint8_t)(rgb & 0xFFu));
}

lv_color_t ps_ui_m3_white(void) {
    return lv_color_make(255, 255, 255);
}

lv_color_t ps_ui_m3_role_color(ps_ui_m3_color_role_t role) {
    return role_color(role);
}

uint32_t ps_ui_m3_role_rgb(ps_ui_m3_color_role_t role) {
    return ps_ui_m3_tokens_color_hex(role);
}

void ps_ui_m3_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_bg(obj, role);
}

void ps_ui_m3_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_fill(obj, role);
}

void ps_ui_m3_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_fg(obj, role);
}

void ps_ui_m3_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role) {
    ps_ui_m3_style_apply_outline(obj, role);
}

void ps_ui_m3_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape) {
    ps_ui_m3_style_apply_shape(obj, shape);
}

bool ps_ui_m3_dark(void) {
    return s_mode == PS_UI_M3_MODE_DARK;
}

bool ps_ui_m3_decorations_enabled(void) {
    return !s_frozen && resolve_motion() == M3_EXPRESSIVE && ps_ui_m3_motion_decorations_enabled();
}

uint32_t ps_ui_m3_generation(void) {
    return s_generation;
}

static inline float ui_m3_clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

uint32_t ps_ui_m3_mix_rgb(uint32_t a, uint32_t b, float t) {
    t = ui_m3_clamp01(t);
    uint32_t ar = (a >> 16) & 0xFFu, ag = (a >> 8) & 0xFFu, ab = a & 0xFFu;
    uint32_t br = (b >> 16) & 0xFFu, bg = (b >> 8) & 0xFFu, bb = b & 0xFFu;
    uint32_t r = (uint32_t)((float)ar + (float)((int32_t)br - (int32_t)ar) * t);
    uint32_t g = (uint32_t)((float)ag + (float)((int32_t)bg - (int32_t)ag) * t);
    uint32_t bl = (uint32_t)((float)ab + (float)((int32_t)bb - (int32_t)ab) * t);
    return (r << 16) | (g << 8) | bl;
}

uint32_t ps_ui_m3_lighten_rgb(uint32_t rgb, float t) {
    const uint32_t white = (255u << 16) | (255u << 8) | 255u;
    return ps_ui_m3_mix_rgb(rgb, white, t);
}

uint32_t ps_ui_m3_darken_rgb(uint32_t rgb, float t) {
    return ps_ui_m3_mix_rgb(rgb, 0u, t);
}
