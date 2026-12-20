/*
 * Purpose: Internal bridge between wizard shell, step builders, and extra helpers.
 * Ownership: Wizard shell owns overlay state; helpers append children to caller parents.
 * Threading: Single UI thread only; rebuild callbacks are lv_async_call-safe.
 * Lifetime: No heap; widgets are LVGL-owned by the wizard root or caller parent.
 * Related: ps_wizard.c, ps_wizard_steps.c, ps_wizard_extra.c, ps_wizard.h
 */
#ifndef PS_WIZARD_INT_H
#define PS_WIZARD_INT_H

#include <stdbool.h>

#include "lvgl.h"

void ps_wizard_build_step(lv_obj_t *body, int32_t step, bool (*active)(void),
                          void (*rebuild)(void *));
void ps_wizard_rebuild(void *unused);
void ps_wizard_build_header(lv_obj_t *parent, int32_t step);
void ps_wizard_build_finish_details(lv_obj_t *parent);
lv_obj_t *ps_wizard_build_guide_toggle(lv_obj_t *parent);
bool ps_wizard_guide_enabled(void);
void ps_wizard_guide_reset(void);

#endif /* PS_WIZARD_INT_H */
