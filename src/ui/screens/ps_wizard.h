/*
 * Purpose: First-boot 5-step setup wizard overlay API (welcome, orientation, network, theme,
 * finish). Ownership: Overlay root and scanner timer are LVGL/module-owned; callers only
 * query/open/close. Threading: Single UI thread only; step changes outside click events rebuild
 * synchronously. Lifetime: Overlay lives on ps_ui_layer() until close or layer clean; delete resets
 * module state. Related: ui/screens/ps_wizard.c, ui/screens/ps_wizard_steps.c, ui/ps_ui.h
 */
#ifndef PS_WIZARD_H
#define PS_WIZARD_H

#include <stdbool.h>
#include <stdint.h>

bool ps_wizard_active(void);
bool ps_wizard_open(void);
void ps_wizard_close(void);
int32_t ps_wizard_step(void);
void ps_wizard_show_step(int32_t step);

#endif /* PS_WIZARD_H */
