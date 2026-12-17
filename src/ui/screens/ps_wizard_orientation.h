/*
 * Purpose: Declares the wizard screen-orientation step builder.
 * Ownership: Appends LVGL children to the caller's wizard body; no static widget state.
 * Threading: Single UI thread; rotation changes defer via lv_async_call.
 * Lifetime: Widgets are LVGL-owned by the wizard body; no heap state.
 * Related: ui/screens/ps_wizard_orientation.c, ps_wizard_steps.c, ps_wizard_int.h
 */
#ifndef PS_WIZARD_ORIENTATION_H
#define PS_WIZARD_ORIENTATION_H

#include "lvgl.h"

void ps_wizard_build_orientation_step(lv_obj_t *body);

#endif /* PS_WIZARD_ORIENTATION_H */
