/*
 * Purpose: Declares the Spool Editor remaining-filament draft row with g/m unit conversion.
 * Ownership: Owns static draft scalars and row widgets under the caller's modal body.
 * Thread/reentrancy: Single UI thread only; change callback fires after draft edits.
 * Allocation/lifetime: Static bounded state; widgets are LVGL-owned and reset on build.
 * Related: ui/screens/ps_spools_editor.c, ui/screens/ps_spools_host.h, libs/m3e/ps_ui_m3_button.h
 */
#ifndef PS_SPOOLS_REMAINING_H
#define PS_SPOOLS_REMAINING_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#include "ui/screens/ps_spools_host.h"

typedef void (*ps_spools_remaining_cb)(void *user);

/* Derives draft grams/total from a host slot and optional Spoolman spool. */
void ps_spools_remaining_derive(const ps_spool_host_slot *slot, const ps_spool *spool, float *grams,
                                float *total);
/* Standard 1.75 mm filament grams per metre for material (PLA default density). */
float ps_spools_remaining_grams_per_m(const char *material);
/* Builds the optional Remaining row with g/m toggle, stepper, and numeric input. */
void ps_spools_remaining_build(lv_obj_t *parent, const char *material, float grams, float total_g,
                               ps_spools_remaining_cb cb, void *user);
void ps_spools_remaining_set_material(const char *material);
void ps_spools_remaining_set_values(float grams, float total_g);
float ps_spools_remaining_grams(void);
float ps_spools_remaining_total_g(void);
uint8_t ps_spools_remaining_pct(void);
bool ps_spools_remaining_touched(void);

#endif /* PS_SPOOLS_REMAINING_H */
