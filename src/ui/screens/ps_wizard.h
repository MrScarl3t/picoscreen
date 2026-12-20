/*
 * Purpose: First-boot five-step setup wizard overlay API.
 * Ownership: LVGL owns the overlay root; the module owns the scanner timer.
 * Threading: Single UI thread; step changes rebuild synchronously outside click events.
 * Lifetime: Overlay lives on ps_ui_layer() until close or layer clean; deletion resets state.
 * Related: ui/screens/ps_wizard.c, ui/screens/ps_wizard_steps.c, ui/ps_ui.h.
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
