/*
 * Purpose: Compact HSL filament colour picker modal with live swatch/hex preview.
 * Ownership: Creates one modal scrim under the caller's layer; callback result is copied.
 * Thread/reentrancy: Single UI thread only; only one picker dialog is active at a time.
 * Allocation/lifetime: Small dialog state freed on delete; widgets are LVGL-owned.
 * Related: ui/screens/ps_spools_editor.c, ui/screens/ps_modals.h, libs/m3e/ps_ui_m3_inputs.h
 */
#ifndef PS_MODAL_SPOOL_COLOR_H
#define PS_MODAL_SPOOL_COLOR_H

#include <stdint.h>

#include "lvgl.h"

typedef void (*ps_spool_color_apply_cb)(uint32_t rgb, void *user);

void ps_modal_spool_color_open(lv_obj_t *parent, uint32_t initial_rgb,
                               ps_spool_color_apply_cb on_apply, void *user);

#endif /* PS_MODAL_SPOOL_COLOR_H */
