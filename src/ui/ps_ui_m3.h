/*
 * Purpose: Bridges PicoScreen UI tokens, typography, icons, and style updates to m3_factory.
 * Ownership: Owns one static m3_context_t and a bounded timer tracking table.
 * Threading: Single UI thread only; no locking.
 * Lifetime: Static storage; LVGL styles and timers remain caller-owned.
 * Related: ui/ps_ui_style.c, ui/ps_ui.c, third_party/m3_factory
 */
#ifndef PS_UI_M3_H
#define PS_UI_M3_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "m3_core.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_ui_types.h"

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

typedef enum {
    PS_UI_M3_SHAPE_NONE = 0,
    PS_UI_M3_SHAPE_XS,
    PS_UI_M3_SHAPE_SM,
    PS_UI_M3_SHAPE_MD,
    PS_UI_M3_SHAPE_LG,
    PS_UI_M3_SHAPE_XL,
    PS_UI_M3_SHAPE_XXL,
    PS_UI_M3_SHAPE_FULL
} ps_ui_m3_shape_t;

/* Installs the Material 3 display theme once and refreshes the bridge context. */
void ps_ui_m3_init(lv_display_t *display);
/* Rebuilds the bridge context from the active m3e palette, scale, and motion mode. */
void ps_ui_m3_update(void);
const m3_context_t *ps_ui_m3_context(void);

/* First-party token access for migrated widgets; no m3e types in widget sources. */
lv_color_t ps_ui_m3_role_color(ps_ui_m3_color_role_t role);
uint32_t ps_ui_m3_role_rgb(ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_bg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_fill(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_fg(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_outline(lv_obj_t *obj, ps_ui_m3_color_role_t role);
void ps_ui_m3_apply_shape(lv_obj_t *obj, ps_ui_m3_shape_t shape);
int32_t ps_ui_m3_shape_radius(ps_ui_m3_shape_t shape);
int32_t ps_ui_m3_space(int32_t units);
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

/* Freezes decorative template timers during dark/AOD/lock/fault/hidden states. */
void ps_ui_m3_set_frozen(bool frozen);
bool ps_ui_m3_frozen(void);
void ps_ui_m3_track_timer(lv_timer_t *timer);
void ps_ui_m3_untrack_timer(lv_timer_t *timer);

/* Material 3 Roboto 400/500 resolution with the bundled Montserrat fallback. */
const lv_font_t *ps_ui_m3_font_px(int32_t px, uint16_t weight);
const lv_font_t *ps_ui_m3_font_resolve(const lv_font_t *legacy);

/* Material Symbols Outlined helper for migrated chrome. */
lv_obj_t *ps_ui_m3_symbol(lv_obj_t *parent, m3_material_symbol_t glyph, float slot_dp,
                          float live_dp, m3e_role_t role);

/* Local style helpers shared by migrated shell and overlay modules. */
void ps_ui_m3_num(lv_obj_t *obj, lv_style_prop_t prop, int32_t value, lv_style_selector_t sel);
void ps_ui_m3_ptr(lv_obj_t *obj, lv_style_prop_t prop, const void *value, lv_style_selector_t sel);
void ps_ui_m3_color(lv_obj_t *obj, lv_style_prop_t prop, lv_color_t value, lv_style_selector_t sel);
void ps_ui_m3_role(lv_obj_t *obj, lv_style_prop_t prop, m3e_role_t role, lv_style_selector_t sel);
void ps_ui_m3_rgb(lv_obj_t *obj, lv_style_prop_t prop, uint32_t rgb, lv_style_selector_t sel);

#endif /* PS_UI_M3_H */
