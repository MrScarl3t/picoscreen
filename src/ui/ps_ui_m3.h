/*
 * Purpose: First-party bridge for UI palette tokens, styles, typography, motion, and m3_factory.
 * Ownership: Owns static token tables, one m3_context_t, and a bounded timer tracking table.
 * Threading: Single UI thread only; no locking.
 * Lifetime: Static storage; LVGL styles and tracked timers remain caller-owned.
 * Related: ui/ps_ui_m3.c, ui/ps_ui_style.c, core/ps_ui_palette.h, third_party/m3_factory
 */
#ifndef PS_UI_M3_H
#define PS_UI_M3_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "m3_core.h"
#include "ui/ps_ui_mode.h"

typedef enum {
    PS_UI_M3_ROLE_PRIMARY = 0,
    PS_UI_M3_ROLE_ON_PRIMARY,
    PS_UI_M3_ROLE_PRIMARY_CONTAINER,
    PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER,
    PS_UI_M3_ROLE_SECONDARY,
    PS_UI_M3_ROLE_ON_SECONDARY,
    PS_UI_M3_ROLE_SECONDARY_CONTAINER,
    PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER,
    PS_UI_M3_ROLE_TERTIARY,
    PS_UI_M3_ROLE_ON_TERTIARY,
    PS_UI_M3_ROLE_TERTIARY_CONTAINER,
    PS_UI_M3_ROLE_ON_TERTIARY_CONTAINER,
    PS_UI_M3_ROLE_SURFACE,
    PS_UI_M3_ROLE_SURFACE_LOW,
    PS_UI_M3_ROLE_SURFACE_CONTAINER,
    PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH,
    PS_UI_M3_ROLE_ON_SURFACE,
    PS_UI_M3_ROLE_ON_SURFACE_VARIANT,
    PS_UI_M3_ROLE_OUTLINE,
    PS_UI_M3_ROLE_OUTLINE_VARIANT,
    PS_UI_M3_ROLE_ERROR,
    PS_UI_M3_ROLE_ON_ERROR,
    PS_UI_M3_ROLE_ERROR_CONTAINER,
    PS_UI_M3_ROLE_ON_ERROR_CONTAINER,
    PS_UI_M3_ROLE_WARNING,
    PS_UI_M3_ROLE_ON_WARNING,
    PS_UI_M3_ROLE_SUCCESS,
    PS_UI_M3_ROLE_ON_SUCCESS,
    PS_UI_M3_ROLE_SHADOW,
    PS_UI_M3_ROLE_SCRIM,
    PS_UI_M3_ROLE_COUNT
} ps_ui_m3_color_role_t;

typedef ps_ui_m3_color_role_t ps_ui_m3_role_t;

#define PS_UI_M3_ROLE_SURFACE_HIGH PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH

typedef enum {
    PS_UI_M3_SHAPE_NONE = 0,
    PS_UI_M3_SHAPE_XS,
    PS_UI_M3_SHAPE_SM,
    PS_UI_M3_SHAPE_MD,
    PS_UI_M3_SHAPE_LG,
    PS_UI_M3_SHAPE_XL,
    PS_UI_M3_SHAPE_XXL,
    PS_UI_M3_SHAPE_FULL,
    PS_UI_M3_SHAPE_COUNT
} ps_ui_m3_shape_t;

typedef enum {
    PS_UI_M3_TEXT_LABEL = 0,
    PS_UI_M3_TEXT_BODY,
    PS_UI_M3_TEXT_TITLE,
    PS_UI_M3_TEXT_HEADLINE,
    PS_UI_M3_TEXT_MICRO,
    PS_UI_M3_TEXT_CAPTION,
    PS_UI_M3_TEXT_COUNT
} ps_ui_m3_text_role_t;

typedef enum {
    PS_UI_M3_FONT_SANS = 0,
    PS_UI_M3_FONT_MONO,
    PS_UI_M3_FONT_COMPACT
} ps_ui_m3_font_family_t;

typedef enum {
    PS_UI_M3_MOTION_OFF = 0,
    PS_UI_M3_MOTION_ESSENTIAL,
    PS_UI_M3_MOTION_EXPRESSIVE
} ps_ui_m3_motion_mode_t;

typedef enum { PS_UI_M3_SPRING_SPATIAL = 0, PS_UI_M3_SPRING_EFFECTS } ps_ui_m3_spring_kind_t;

typedef lv_anim_path_cb_t ps_ui_m3_motion_path_t;

/* Installs the Material 3 display theme once and refreshes the bridge context. */
void ps_ui_m3_init(lv_display_t *display);
/* Rebuilds the bridge context from the active palette, scale, and motion mode. */
void ps_ui_m3_update(void);
const m3_context_t *ps_ui_m3_context(void);

/* First-party token access for migrated widgets. */
lv_color_t ps_ui_m3_role_color(ps_ui_m3_color_role_t role);
uint32_t ps_ui_m3_role_rgb(ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape);
int32_t ps_ui_m3_shape_radius(ps_ui_m3_shape_t shape);
int32_t ps_ui_m3_space(int32_t units);
/* Density for first-party layout values expressed in dp. */
m3_density_t ps_ui_m3_layout_density(void);
int32_t ps_ui_m3_scale_px(int32_t px);
bool ps_ui_m3_compact(void);
bool ps_ui_m3_dark(void);
bool ps_ui_m3_decorations_enabled(void);
uint32_t ps_ui_m3_generation(void);
lv_color_t ps_ui_m3_color_from_rgb(uint32_t rgb);
lv_color_t ps_ui_m3_white(void);
uint32_t ps_ui_m3_mix_rgb(uint32_t a, uint32_t b, float t);
uint32_t ps_ui_m3_lighten_rgb(uint32_t rgb, float t);
uint32_t ps_ui_m3_darken_rgb(uint32_t rgb, float t);

/* Token table lifecycle and metrics. */
void ps_ui_m3_tokens_init(uint32_t seed_rgb, ps_ui_m3_mode_t mode);
void ps_ui_m3_tokens_retheme(uint32_t seed_rgb, ps_ui_m3_mode_t mode);
void ps_ui_m3_tokens_set_seed(uint32_t seed_rgb);
void ps_ui_m3_tokens_set_mode(ps_ui_m3_mode_t mode);
uint32_t ps_ui_m3_tokens_seed(void);
ps_ui_m3_mode_t ps_ui_m3_tokens_mode(void);
ps_ui_m3_mode_t ps_ui_m3_mode(void);
void ps_ui_m3_tokens_set_font_family(ps_ui_m3_font_family_t family);
ps_ui_m3_font_family_t ps_ui_m3_tokens_font_family(void);
const lv_font_t *ps_ui_m3_tokens_font_resolve(const lv_font_t *font);
void ps_ui_m3_tokens_set_scale_pct(int32_t pct);
int32_t ps_ui_m3_tokens_scale_pct(void);
int32_t ps_ui_m3_tokens_scale_px(int32_t px);
int32_t ps_ui_m3_tokens_panel_dp(int32_t pixels);
int32_t ps_ui_m3_panel_dp(int32_t pixels);
bool ps_ui_m3_tokens_compact(void);
void ps_ui_m3_tokens_set_compact(bool compact);
uint32_t ps_ui_m3_tokens_hsl_to_rgb(double hue_deg, double sat_pct, double light_pct);
uint32_t ps_ui_m3_hsl_to_rgb(double hue_deg, double sat_pct, double light_pct);
uint32_t ps_ui_m3_tokens_color_hex(ps_ui_m3_color_role_t role);
uint32_t ps_ui_m3_color_hex(ps_ui_m3_color_role_t role);
lv_color_t ps_ui_m3_tokens_color(ps_ui_m3_color_role_t role);
double ps_ui_m3_tokens_role_contrast(ps_ui_m3_color_role_t fg, ps_ui_m3_color_role_t bg);
double ps_ui_m3_role_contrast(ps_ui_m3_color_role_t fg, ps_ui_m3_color_role_t bg);
int32_t ps_ui_m3_tokens_shape_card_radius(void);
int32_t ps_ui_m3_tokens_shape_modal_radius(void);
int32_t ps_ui_m3_shape_card_radius(void);
int32_t ps_ui_m3_shape_modal_radius(void);

/* Shared styles: borrowed const tables, refreshed in place on retheme or scale change. */
const lv_style_t *ps_ui_m3_tokens_bg_style(ps_ui_m3_color_role_t role);
const lv_style_t *ps_ui_m3_tokens_fg_style(ps_ui_m3_color_role_t role);
const lv_style_t *ps_ui_m3_tokens_outline_style(ps_ui_m3_color_role_t role);
const lv_style_t *ps_ui_m3_tokens_shape_style(ps_ui_m3_shape_t shape);
const lv_style_t *ps_ui_m3_tokens_text_style(ps_ui_m3_text_role_t role);
const lv_style_t *ps_ui_m3_bg_style(ps_ui_m3_color_role_t role);
const lv_style_t *ps_ui_m3_fg_style(ps_ui_m3_color_role_t role);
const lv_style_t *ps_ui_m3_outline_style(ps_ui_m3_color_role_t role);
const lv_style_t *ps_ui_m3_shape_style(ps_ui_m3_shape_t shape);
const lv_style_t *ps_ui_m3_text_style(ps_ui_m3_text_role_t role);

/* Shared style wrappers for migrated callers. */
void ps_ui_m3_tokens_style_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_tokens_style_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_tokens_style_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_tokens_style_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_tokens_style_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape);
void ps_ui_m3_tokens_style_apply_text(lv_obj_t *obj, ps_ui_m3_text_role_t text_role,
                                      ps_ui_m3_color_role_t color_role);
void ps_ui_m3_style_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_style_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_style_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_style_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_style_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape);
void ps_ui_m3_style_apply_text(lv_obj_t *obj, ps_ui_m3_text_role_t text_role,
                               ps_ui_m3_color_role_t color_role);
void ps_ui_m3_tokens_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_tokens_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_tokens_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_tokens_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_tokens_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape);
lv_obj_t *ps_ui_m3_tokens_label_create(lv_obj_t *parent, const char *text,
                                       ps_ui_m3_text_role_t text_role,
                                       ps_ui_m3_color_role_t color_role);
lv_obj_t *ps_ui_m3_label_create(lv_obj_t *parent, const char *text, ps_ui_m3_text_role_t text_role,
                                ps_ui_m3_color_role_t color_role);
lv_obj_t *ps_ui_m3_tokens_rainbow_pill_create(lv_obj_t *parent, int32_t width, int32_t height);
lv_obj_t *ps_ui_m3_rainbow_pill_create(lv_obj_t *parent, int32_t width, int32_t height);

/* Motion policy, spring paths, and speed scaling. */
void ps_ui_m3_motion_set_mode(ps_ui_m3_motion_mode_t mode);
ps_ui_m3_motion_mode_t ps_ui_m3_motion_mode(void);
bool ps_ui_m3_motion_suspended(void);
void ps_ui_m3_motion_set_decorations_paused(bool paused);
bool ps_ui_m3_motion_decorations_enabled(void);
void ps_ui_m3_motion_set_speed(uint32_t percent);
int32_t ps_ui_m3_motion_get_speed(void);
lv_anim_path_cb_t ps_ui_m3_motion_path(ps_ui_m3_spring_kind_t spring);
uint32_t ps_ui_m3_motion_duration(ps_ui_m3_spring_kind_t spring, uint32_t base_ms);

/* Freezes decorative template timers during dark/AOD/lock/fault/hidden states. */
void ps_ui_m3_set_frozen(bool frozen);
bool ps_ui_m3_frozen(void);
void ps_ui_m3_track_timer(lv_timer_t *timer);
void ps_ui_m3_untrack_timer(lv_timer_t *timer);

/* Material 3 Roboto 400/500 resolution (Regular <=36 px, Medium <=28 px). */
const lv_font_t *ps_ui_m3_font_px(int32_t px, uint16_t weight);
const lv_font_t *ps_ui_m3_font_base(int32_t px);
const lv_font_t *ps_ui_m3_font_resolve(const lv_font_t *legacy);

/* Material Symbols Outlined helper for migrated chrome. */
lv_obj_t *ps_ui_m3_symbol(lv_obj_t *parent, m3_material_symbol_t glyph, float slot_dp,
                          float live_dp, ps_ui_m3_color_role_t role);

/* Local style helpers shared by migrated shell and overlay modules. */
void ps_ui_m3_num(lv_obj_t *obj, lv_style_prop_t prop, int32_t value, lv_style_selector_t sel);
void ps_ui_m3_ptr(lv_obj_t *obj, lv_style_prop_t prop, const void *value, lv_style_selector_t sel);
void ps_ui_m3_color(lv_obj_t *obj, lv_style_prop_t prop, lv_color_t value, lv_style_selector_t sel);
void ps_ui_m3_role(lv_obj_t *obj, lv_style_prop_t prop, ps_ui_m3_color_role_t role,
                   lv_style_selector_t sel);
void ps_ui_m3_rgb(lv_obj_t *obj, lv_style_prop_t prop, uint32_t rgb, lv_style_selector_t sel);

#endif /* PS_UI_M3_H */
