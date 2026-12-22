/*
 * Purpose: Material 3 Expressive design tokens (HCT tonal roles, shapes, spacing, dp scale).
 * Ownership: created and mutated only by the m3e_tokens module; styles are borrowed.
 * Thread/reentrancy: not thread-safe; call from the single owner UI/event-loop thread.
 * Allocation/lifetime: static style tables; no heap; valid after lv_init().
 * Related: m3e_motion, all m3e widgets; lv_style_t role tables consumed via add_style().
 */
#ifndef M3E_TOKENS_H
#define M3E_TOKENS_H

#include "lvgl.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { M3E_MODE_LIGHT = 0, M3E_MODE_DARK } m3e_mode_t;

typedef enum {
    M3E_ROLE_PRIMARY = 0,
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
    M3E_ROLE_COUNT
} m3e_role_t;

/* Alias for high-emphasis surface chips (file-type TXT badges). */
#define M3E_ROLE_SURFACE_HIGH M3E_ROLE_SURFACE_CONTAINER_HIGH

typedef enum {
    M3E_SHAPE_NONE = 0,
    M3E_SHAPE_XS,
    M3E_SHAPE_SM,
    M3E_SHAPE_MD,
    M3E_SHAPE_LG,
    M3E_SHAPE_XL,
    M3E_SHAPE_XXL,
    M3E_SHAPE_FULL,
    M3E_SHAPE_COUNT
} m3e_shape_t;

typedef enum {
    M3E_TEXT_LABEL = 0,
    M3E_TEXT_BODY,
    M3E_TEXT_TITLE,
    M3E_TEXT_HEADLINE,
    M3E_TEXT_MICRO,   /* 10 px: gridline ticks, tiny captions */
    M3E_TEXT_CAPTION, /* 12 px: compact captions and modal headers */
    M3E_TEXT_COUNT
} m3e_text_role_t;

/* Initialise tokens and their shared lv_style_t tables. Call once after lv_init(). */
void m3e_tokens_init(uint32_t seed_rgb, m3e_mode_t mode);

/* Later calls recompute the palette and update every shared style in place. */
void m3e_tokens_retheme(uint32_t seed_rgb, m3e_mode_t mode);
void m3e_tokens_set_seed(uint32_t seed_rgb);
void m3e_tokens_set_mode(m3e_mode_t mode);

uint32_t m3e_tokens_seed(void);
m3e_mode_t m3e_tokens_mode(void);

/* Typeface family: SANS and COMPACT map Montserrat; MONO uses bundled UNSCII. */
typedef enum { M3E_FONT_SANS = 0, M3E_FONT_MONO, M3E_FONT_COMPACT } m3e_font_family_t;

/* Updates shared text styles in place; call before rebuilding widgets after a family change. */
void m3e_tokens_set_font_family(m3e_font_family_t family);
m3e_font_family_t m3e_tokens_font_family(void);
/* Maps bundled Montserrat pointers to active family and dp scale; others pass through. */
const lv_font_t *m3e_font_resolve(const lv_font_t *font);

/* Display density scale percent (default 100, clamped 78..135). 100% is identity.
 * Updating rescales shared typography/spacing/radii styles and reports style change. */
void m3e_tokens_set_scale_pct(int32_t pct);
int32_t m3e_tokens_scale_pct(void);
/* Scales an explicit pixel length by the active density percent (rounding nearest). */
int32_t m3e_scale_px(int32_t px);
/* Converts a measured panel extent to reference units for layout decisions. */
int32_t m3e_panel_dp(int32_t pixels);

/* 0xRRGGBB role colours; contrast ratios use WCAG 2.1 relative luminance. */
/* HSL degrees and percentages to 0xRRGGBB; wraps hue and clamps percentages. */
uint32_t m3e_hsl_to_rgb(double hue_deg, double sat_pct, double light_pct);
uint32_t m3e_color_hex(m3e_role_t role);
lv_color_t m3e_color(m3e_role_t role);
double m3e_role_contrast(m3e_role_t fg, m3e_role_t bg);

/* Shared styles: never free, never mutate from widgets. */
const lv_style_t *m3e_bg_style(m3e_role_t role);
const lv_style_t *m3e_fg_style(m3e_role_t role);
const lv_style_t *m3e_outline_style(m3e_role_t role);
const lv_style_t *m3e_shape_style(m3e_shape_t shape);
const lv_style_t *m3e_text_style(m3e_text_role_t role);

int32_t m3e_shape_radius(m3e_shape_t shape);
int32_t m3e_space(int32_t units);

/* Compact layout follows the active display; override it for tests/simulators. */
bool m3e_tokens_compact(void);
void m3e_tokens_set_compact(bool compact);
int32_t m3e_shape_card_radius(void);
int32_t m3e_shape_modal_radius(void);

/* Convenience wrappers; add shared styles to an object. */
void m3e_style_apply_bg(lv_obj_t *obj, m3e_role_t role);
/* Fill-only shared background (colour + cover opacity; no shape/pad/border). */
void m3e_style_apply_fill(lv_obj_t *obj, m3e_role_t role);
void m3e_style_apply_fg(lv_obj_t *obj, m3e_role_t role);
void m3e_style_apply_outline(lv_obj_t *obj, m3e_role_t role);
void m3e_style_apply_shape(lv_obj_t *obj, m3e_shape_t shape);
void m3e_style_apply_text(lv_obj_t *obj, m3e_text_role_t text_role, m3e_role_t color_role);
lv_obj_t *m3e_label_create(lv_obj_t *parent, const char *text, m3e_text_role_t text_role,
                           m3e_role_t color_role);
/* Rainbow capsule swatch (seven clipped bands) for custom colour pickers. */
lv_obj_t *m3e_rainbow_pill_create(lv_obj_t *parent, int32_t width, int32_t height);

#ifdef __cplusplus
}
#endif

#endif /* M3E_TOKENS_H */
