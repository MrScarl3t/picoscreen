/*
 * Purpose: compact Material 3 inputs: slider, stepper, chip bar and on-screen keyboard.
 * Ownership: widgets belong to the caller's LVGL tree; stepper state freed on delete.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: stepper state and per-button contexts are freed with their widgets.
 * Related: m3e_tokens.
 */
#ifndef M3E_INPUTS_H
#define M3E_INPUTS_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

lv_obj_t *m3e_slider_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value);
void m3e_slider_set_value(lv_obj_t *slider, int32_t value);
int32_t m3e_slider_get_value(const lv_obj_t *slider);

lv_obj_t *m3e_stepper_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value);
void m3e_stepper_set_value(lv_obj_t *stepper, int32_t value);
int32_t m3e_stepper_get_value(const lv_obj_t *stepper);
void m3e_stepper_set_step(lv_obj_t *stepper, int32_t step);

lv_obj_t *m3e_chip_bar_create(lv_obj_t *parent);
lv_obj_t *m3e_chip_bar_add(lv_obj_t *bar, const char *label, bool selected, lv_event_cb_t cb,
                           void *user_data);

/* Select one chip, optionally sliding the pill from the previous index. */
void m3e_chip_bar_select(lv_obj_t *bar, uint32_t previous, uint32_t active, uint32_t duration);

lv_obj_t *m3e_keyboard_create(lv_obj_t *parent, lv_obj_t *textarea);

#ifdef __cplusplus
}
#endif

#endif /* M3E_INPUTS_H */
