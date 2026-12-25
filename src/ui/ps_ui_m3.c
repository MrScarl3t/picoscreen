/*
 * Purpose: Implements the m3_factory bridge for palette, typography, motion, icons, and style
 * updates. Ownership: Owns bridge state; callers own passed objects and timers. Threading: Single
 * UI thread only. Lifetime: Static storage; tracked timers are borrowed until untracked. Related:
 * ui/ps_ui_m3.h, ui/ps_ui_style.c, third_party/m3_factory
 */
#include "ui/ps_ui_m3.h"

#include "core/ps_budget.h"
#include "m3_roboto_fonts.h"
#include "m3e/m3e_motion.h"
#include <lvgl/themes/lv_theme_default.h>

#include <string.h>

#define PS_UI_M3_MAX_TRACKED 12

typedef struct {
    lv_timer_t *timer;
    bool paused_by_bridge;
} ps_ui_m3_tracked_timer_t;

static m3_context_t s_ctx;
static bool s_frozen;
static uint32_t s_generation;
static ps_ui_m3_tracked_timer_t s_tracked[PS_UI_M3_MAX_TRACKED];

static lv_color_t role(m3e_role_t r) {
    return m3e_color(r);
}

static const m3e_role_t s_role_map[PS_UI_M3_ROLE_COUNT] = {
    M3E_ROLE_PRIMARY,
    M3E_ROLE_ON_PRIMARY,
    M3E_ROLE_PRIMARY_CONTAINER,
    M3E_ROLE_ON_PRIMARY_CONTAINER,
    M3E_ROLE_SECONDARY,
    M3E_ROLE_ON_SECONDARY,
    M3E_ROLE_SECONDARY_CONTAINER,
    M3E_ROLE_ON_SECONDARY_CONTAINER,
    M3E_ROLE_TERTIARY,
    M3E_ROLE_ON_TERTIARY,
    M3E_ROLE_TERTIARY_CONTAINER,
    M3E_ROLE_ON_TERTIARY_CONTAINER,
    M3E_ROLE_SURFACE,
    M3E_ROLE_SURFACE_LOW,
    M3E_ROLE_SURFACE_CONTAINER,
    M3E_ROLE_SURFACE_CONTAINER_HIGH,
    M3E_ROLE_ON_SURFACE,
    M3E_ROLE_ON_SURFACE_VARIANT,
    M3E_ROLE_OUTLINE,
    M3E_ROLE_OUTLINE_VARIANT,
    M3E_ROLE_ERROR,
    M3E_ROLE_ON_ERROR,
    M3E_ROLE_ERROR_CONTAINER,
    M3E_ROLE_ON_ERROR_CONTAINER,
    M3E_ROLE_WARNING,
    M3E_ROLE_ON_WARNING,
    M3E_ROLE_SUCCESS,
    M3E_ROLE_ON_SUCCESS,
    M3E_ROLE_SHADOW,
    M3E_ROLE_SCRIM,
};

static const m3e_shape_t s_shape_map[] = {
    M3E_SHAPE_NONE, M3E_SHAPE_XS, M3E_SHAPE_SM,  M3E_SHAPE_MD,
    M3E_SHAPE_LG,   M3E_SHAPE_XL, M3E_SHAPE_XXL, M3E_SHAPE_FULL,
};

static m3e_role_t map_role(ps_ui_m3_color_role_t role_id) {
    if ((unsigned)role_id >= (unsigned)PS_UI_M3_ROLE_COUNT)
        return M3E_ROLE_SURFACE;
    return s_role_map[role_id];
}

static m3e_shape_t map_shape(ps_ui_m3_shape_t shape) {
    if ((unsigned)shape >= sizeof(s_shape_map) / sizeof(s_shape_map[0]))
        return M3E_SHAPE_MD;
    return s_shape_map[shape];
}

static void update_colors(void) {
    m3_colors_t *c = &s_ctx.colors;
    c->primary = role(M3E_ROLE_PRIMARY);
    c->on_primary = role(M3E_ROLE_ON_PRIMARY);
    c->primary_container = role(M3E_ROLE_PRIMARY_CONTAINER);
    c->on_primary_container = role(M3E_ROLE_ON_PRIMARY_CONTAINER);
    c->secondary = role(M3E_ROLE_SECONDARY);
    c->on_secondary = role(M3E_ROLE_ON_SECONDARY);
    c->secondary_container = role(M3E_ROLE_SECONDARY_CONTAINER);
    c->on_secondary_container = role(M3E_ROLE_ON_SECONDARY_CONTAINER);
    c->tertiary = role(M3E_ROLE_TERTIARY);
    c->on_tertiary = role(M3E_ROLE_ON_TERTIARY);
    c->tertiary_container = role(M3E_ROLE_TERTIARY_CONTAINER);
    c->on_tertiary_container = role(M3E_ROLE_ON_TERTIARY_CONTAINER);
    c->error = role(M3E_ROLE_ERROR);
    c->on_error = role(M3E_ROLE_ON_ERROR);
    c->error_container = role(M3E_ROLE_ERROR_CONTAINER);
    c->on_error_container = role(M3E_ROLE_ON_ERROR_CONTAINER);
    c->surface = role(M3E_ROLE_SURFACE);
    c->on_surface = role(M3E_ROLE_ON_SURFACE);
    c->surface_variant = role(M3E_ROLE_SURFACE_CONTAINER);
    c->on_surface_variant = role(M3E_ROLE_ON_SURFACE_VARIANT);
    c->surface_bright = role(M3E_ROLE_SURFACE_CONTAINER_HIGH);
    c->surface_dim = role(M3E_ROLE_SURFACE_LOW);
    c->surface_tint = role(M3E_ROLE_PRIMARY);
    c->surface_container_lowest = role(M3E_ROLE_SURFACE_LOW);
    c->surface_container_low = role(M3E_ROLE_SURFACE_LOW);
    c->surface_container = role(M3E_ROLE_SURFACE_CONTAINER);
    c->surface_container_high = role(M3E_ROLE_SURFACE_CONTAINER_HIGH);
    c->surface_container_highest = role(M3E_ROLE_SURFACE_CONTAINER_HIGH);
    c->inverse_surface = role(M3E_ROLE_ON_SURFACE);
    c->inverse_on_surface = role(M3E_ROLE_SURFACE);
    c->inverse_primary = role(M3E_ROLE_PRIMARY);
    c->outline = role(M3E_ROLE_OUTLINE);
    c->outline_variant = role(M3E_ROLE_OUTLINE_VARIANT);
    c->scrim = role(M3E_ROLE_SCRIM);
    c->shadow = role(M3E_ROLE_SHADOW);
    c->primary_fixed = role(M3E_ROLE_PRIMARY);
    c->primary_fixed_dim = role(M3E_ROLE_PRIMARY);
    c->on_primary_fixed = role(M3E_ROLE_ON_PRIMARY);
    c->on_primary_fixed_variant = role(M3E_ROLE_ON_PRIMARY_CONTAINER);
    c->secondary_fixed = role(M3E_ROLE_SECONDARY);
    c->secondary_fixed_dim = role(M3E_ROLE_SECONDARY);
    c->on_secondary_fixed = role(M3E_ROLE_ON_SECONDARY);
    c->on_secondary_fixed_variant = role(M3E_ROLE_ON_SECONDARY_CONTAINER);
    c->tertiary_fixed = role(M3E_ROLE_TERTIARY);
    c->tertiary_fixed_dim = role(M3E_ROLE_TERTIARY);
    c->on_tertiary_fixed = role(M3E_ROLE_ON_TERTIARY);
    c->on_tertiary_fixed_variant = role(M3E_ROLE_ON_TERTIARY_CONTAINER);
}

static m3_motion_t resolve_motion(void) {
    const ps_tier_budget *tier = ps_tier_current();
    if (s_frozen || (tier && tier->tier <= PS_TIER_ECO))
        return M3_REDUCED;
    switch (m3e_motion_mode()) {
    case M3E_MOTION_OFF:
        return M3_REDUCED;
    case M3E_MOTION_ESSENTIAL:
        return M3_STANDARD;
    default:
        return M3_EXPRESSIVE;
    }
}

void ps_ui_m3_update(void) {
    s_ctx.density.dpi = 160.0f;
    s_ctx.density.font_scale = (float)m3e_tokens_scale_pct() / 100.0f;
    update_colors();
    s_ctx.motion = resolve_motion();
    s_generation++;
}

void ps_ui_m3_init(lv_display_t *display) {
    if (display) {
        m3_theme_install(display);
        /* Legacy m3e widgets rely on LVGL's default scrollbar and focus styles. */
        lv_theme_t *fallback = lv_theme_default_get();
        if (!fallback)
            fallback =
                lv_theme_default_init(display, lv_palette_main(LV_PALETTE_BLUE),
                                      lv_palette_main(LV_PALETTE_RED), false, LV_FONT_DEFAULT);
        if (fallback) {
            lv_display_set_theme(display, fallback);
            lv_obj_t *screen = lv_display_get_screen_active(display);
            if (screen)
                ps_ui_m3_ptr(screen, LV_STYLE_TEXT_FONT, m3_roboto_font_nearest(14, 400), 0);
        }
    }
    ps_ui_m3_update();
}

const m3_context_t *ps_ui_m3_context(void) {
    return &s_ctx;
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

static int32_t font_base_px(const lv_font_t *font) {
    if (!font)
        return 0;
    const struct {
        int32_t px;
        const lv_font_t *font;
    } fonts[] = {
#if LV_FONT_MONTSERRAT_10
        {10, &lv_font_montserrat_10},
#endif
#if LV_FONT_MONTSERRAT_12
        {12, &lv_font_montserrat_12},
#endif
#if LV_FONT_MONTSERRAT_14
        {14, &lv_font_montserrat_14},
#endif
#if LV_FONT_MONTSERRAT_16
        {16, &lv_font_montserrat_16},
#endif
#if LV_FONT_MONTSERRAT_18
        {18, &lv_font_montserrat_18},
#endif
#if LV_FONT_MONTSERRAT_20
        {20, &lv_font_montserrat_20},
#endif
#if LV_FONT_MONTSERRAT_22
        {22, &lv_font_montserrat_22},
#endif
#if LV_FONT_MONTSERRAT_24
        {24, &lv_font_montserrat_24},
#endif
#if LV_FONT_MONTSERRAT_28
        {28, &lv_font_montserrat_28},
#endif
#if LV_FONT_MONTSERRAT_30
        {30, &lv_font_montserrat_30},
#endif
#if LV_FONT_MONTSERRAT_34
        {34, &lv_font_montserrat_34},
#endif
#if LV_FONT_MONTSERRAT_36
        {36, &lv_font_montserrat_36},
#endif
    };
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); i++) {
        if (fonts[i].font == font)
            return fonts[i].px;
    }
    return 0;
}

const lv_font_t *ps_ui_m3_font_px(int32_t px, uint16_t weight) {
    int32_t target = m3e_scale_px(px);
    if (m3e_tokens_font_family() == M3E_FONT_COMPACT)
        target = (target * 85 + 50) / 100;
    if (target < 10)
        target = 10;
    const lv_font_t *font = m3_roboto_font_nearest(target, weight);
    return font ? font
                : m3e_font_resolve(px == 10   ? &lv_font_montserrat_10
                                   : px == 12 ? &lv_font_montserrat_12
                                   : px == 14 ? &lv_font_montserrat_14
                                   : px == 16 ? &lv_font_montserrat_16
                                   : px == 18 ? &lv_font_montserrat_18
                                   : px == 20 ? &lv_font_montserrat_20
                                   : px == 22 ? &lv_font_montserrat_22
                                   : px == 24 ? &lv_font_montserrat_24
                                   : px == 28 ? &lv_font_montserrat_28
                                   : px == 30 ? &lv_font_montserrat_30
                                   : px == 34 ? &lv_font_montserrat_34
                                              : &lv_font_montserrat_36);
}

const lv_font_t *ps_ui_m3_font_resolve(const lv_font_t *legacy) {
    if (!legacy)
        return NULL;
    int32_t px = font_base_px(legacy);
    if (px <= 0 || m3e_tokens_font_family() == M3E_FONT_MONO)
        return m3e_font_resolve(legacy);
    const lv_font_t *font = ps_ui_m3_font_px(px, 400);
    return font ? font : m3e_font_resolve(legacy);
}

lv_obj_t *ps_ui_m3_symbol(lv_obj_t *parent, m3_material_symbol_t glyph, float slot_dp,
                          float live_dp, m3e_role_t role_color) {
    if (!parent)
        return NULL;
    lv_obj_t *image = lv_image_create(parent);
    if (!image)
        return NULL;
    float live = live_dp > 0.0f ? live_dp : (slot_dp > 0.0f ? slot_dp : 20.0f);
    if (!m3_material_symbol_apply_sized(image, glyph, s_ctx.density, m3e_color(role_color), live)) {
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

void ps_ui_m3_role(lv_obj_t *obj, lv_style_prop_t prop, m3e_role_t role_color,
                   lv_style_selector_t sel) {
    ps_ui_m3_color(obj, prop, m3e_color(role_color), sel);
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

lv_color_t ps_ui_m3_role_color(ps_ui_m3_color_role_t role_id) {
    return m3e_color(map_role(role_id));
}

uint32_t ps_ui_m3_role_rgb(ps_ui_m3_color_role_t role_id) {
    return m3e_color_hex(map_role(role_id));
}

void ps_ui_m3_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role_id) {
    m3e_style_apply_bg(obj, map_role(role_id));
}

void ps_ui_m3_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role_id) {
    m3e_style_apply_fill(obj, map_role(role_id));
}

void ps_ui_m3_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role_id) {
    m3e_style_apply_fg(obj, map_role(role_id));
}

void ps_ui_m3_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role_id) {
    m3e_style_apply_outline(obj, map_role(role_id));
}

void ps_ui_m3_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape) {
    m3e_style_apply_shape(obj, map_shape(shape));
}

int32_t ps_ui_m3_shape_radius(ps_ui_m3_shape_t shape) {
    return m3e_shape_radius(map_shape(shape));
}

int32_t ps_ui_m3_space(int32_t units) {
    return m3e_space(units);
}

int32_t ps_ui_m3_scale_px(int32_t px) {
    return m3e_scale_px(px);
}

bool ps_ui_m3_compact(void) {
    return m3e_tokens_compact();
}

bool ps_ui_m3_dark(void) {
    return m3e_tokens_mode() == M3E_MODE_DARK;
}

bool ps_ui_m3_decorations_enabled(void) {
    return !s_frozen && resolve_motion() == M3_EXPRESSIVE && m3e_motion_decorations_enabled();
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
