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

/* Installs the Material 3 display theme once and refreshes the bridge context. */
void ps_ui_m3_init(lv_display_t *display);
/* Rebuilds the bridge context from the active m3e palette, scale, and motion mode. */
void ps_ui_m3_update(void);
const m3_context_t *ps_ui_m3_context(void);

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
