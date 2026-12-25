/*
 * Purpose: Custom seed-colour picker modal and shared seed-swatch row API.
 * Ownership: Modal scrim self-deletes; caller owns the seed-row parent.
 * Threading: Single UI thread; Apply defers seed persistence through lv_async_call.
 * Lifetime: Widgets are LVGL-owned; transient modal state is freed on delete.
 * Related: ps_modals.h, ui/widgets/ps_ui_inputs.h, ui/ps_ui.h
 */
#ifndef PS_MODAL_COLOR_H
#define PS_MODAL_COLOR_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

/* Opens the compact HSL custom-colour modal on parent (or ps_ui_layer()). */
void ps_modal_color_open(lv_obj_t *parent);

/* Builds the six seed presets plus the seventh rainbow custom-colour pill. */
lv_obj_t *ps_modal_color_seed_row(lv_obj_t *parent, int32_t button_size, int32_t swatch_size,
                                  bool wrap);

#endif /* PS_MODAL_COLOR_H */
