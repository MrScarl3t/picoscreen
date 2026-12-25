/*
 * Purpose: Horizontal multi-tool filter pill row (All (N), T0..Tn) for the Spools toolbar.
 * Ownership: Creates the filter row under parent; module owns one static selection index.
 * Thread/reentrancy: Single UI thread only; callbacks refresh the screen synchronously.
 * Allocation/lifetime: Static bounded index; widgets are LVGL-owned and rebuilt per screen.
 * Related: ui/screens/ps_spools.c, ui/ps_ui.h, libs/m3e/ps_ui_m3_button.h
 */
#ifndef PS_SPOOLS_FILTER_H
#define PS_SPOOLS_FILTER_H

#include <stdint.h>

#include "lvgl.h"

/* Returns -1 for All, otherwise the selected tool index (0..tools-1). */
int32_t ps_spools_filter_selected(void);
void ps_spools_filter_reset(void);
void ps_spools_filter_select(int32_t selected);
/* Builds the scrollable pill row; visible only when tools > 1. */
void ps_spools_filter_build(lv_obj_t *parent, uint8_t total, uint8_t tools);

#endif /* PS_SPOOLS_FILTER_H */
