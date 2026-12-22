/*
 * Purpose: 13-swatch filament preset grid plus Custom colour pill for the spool editor.
 * Ownership: Creates swatches under parent; module owns static selection callbacks only.
 * Thread/reentrancy: Single UI thread only; Custom opens the modal picker above the editor.
 * Allocation/lifetime: Static bounded button pointers; widgets are LVGL-owned.
 * Related: ui/screens/ps_spools_editor.c, ui/screens/ps_modal_spool_color.h
 */
#ifndef PS_SPOOLS_COLOR_GRID_H
#define PS_SPOOLS_COLOR_GRID_H

#include <stdint.h>

#include "lvgl.h"

typedef void (*ps_spool_color_pick_cb)(uint32_t rgb, void *user);

/* First preset RGB used when an empty slot opens the editor. */
uint32_t ps_spools_color_grid_default(void);
/* Builds the 13 presets and Custom pill; invokes cb on every preset/custom pick. */
void ps_spools_color_grid_build(lv_obj_t *parent, lv_obj_t *custom_parent, uint32_t initial_rgb,
                                ps_spool_color_pick_cb on_pick, void *user);
/* Syncs swatch checkmarks after an external draft colour change (e.g. quick pick). */
void ps_spools_color_grid_select(uint32_t rgb);

#endif /* PS_SPOOLS_COLOR_GRID_H */
