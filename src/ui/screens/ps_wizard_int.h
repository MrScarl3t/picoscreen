/*
 * Purpose: Internal bridge between the wizard shell and its step content builders.
 * Ownership: Wizard shell owns overlay state; step builders only append children.
 * Threading: Single UI thread only; rebuild callbacks are lv_async_call-safe.
 * Lifetime: No heap; step widgets are LVGL-owned by the wizard root.
 * Related: ps_wizard.c, ps_wizard_steps.c, ps_wizard.h
 */
#ifndef PS_WIZARD_INT_H
#define PS_WIZARD_INT_H

#include "lvgl.h"

void ps_wizard_build_step(lv_obj_t *body, int32_t step);
void ps_wizard_rebuild(void *unused);

#endif /* PS_WIZARD_INT_H */
