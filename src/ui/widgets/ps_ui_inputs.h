/*
 * Purpose: shared Material 3 inputs, slider, chip/filter bars, and progress indicators.
 * Ownership: widgets live in the caller's LVGL tree; state is widget-owned.
 * Thread/reentrancy: single UI thread only; value callbacks may delete widgets.
 * Allocation/lifetime: state freed on LV_EVENT_DELETE; timers deleted with widget.
 * Related: ui/ps_ui_m3.h, ui/widgets/ps_ui_inputs.c
 */
#ifndef PS_UI_INPUTS_H
#define PS_UI_INPUTS_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "m3_tpl_checkbox.h"
#include "m3_tpl_switch.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps_ui_radio_group ps_ui_radio_group;

lv_obj_t *ps_ui_m3_switch_create(lv_obj_t *parent, const m3_tpl_switch_cfg_t *cfg,
                                 m3_tpl_switch_state_t **out_state);
lv_obj_t *ps_ui_m3_checkbox_create(lv_obj_t *parent, const m3_tpl_checkbox_cfg_t *cfg);
ps_ui_radio_group *ps_ui_m3_radio_group_create(lv_obj_t *parent);
lv_obj_t *ps_ui_m3_radio_create(lv_obj_t *parent, ps_ui_radio_group *group, const char *label,
                                bool selected, bool disabled, void (*activate)(void *), void *user);

lv_obj_t *ps_ui_m3_slider_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value);
bool ps_ui_m3_is_slider(const lv_obj_t *obj);
/* Model updates cancel an in-progress glide without emitting slider events. */
void ps_ui_m3_slider_set_value(lv_obj_t *slider, int32_t value);
void ps_ui_m3_slider_set_range(lv_obj_t *slider, int32_t min, int32_t max, int32_t value);
int32_t ps_ui_m3_slider_get_value(const lv_obj_t *slider);

lv_obj_t *ps_ui_m3_stepper_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value);
void ps_ui_m3_stepper_set_value(lv_obj_t *stepper, int32_t value);
int32_t ps_ui_m3_stepper_get_value(const lv_obj_t *stepper);
void ps_ui_m3_stepper_set_step(lv_obj_t *stepper, int32_t step);

lv_obj_t *ps_ui_m3_chip_bar_create(lv_obj_t *parent);
lv_obj_t *ps_ui_m3_chip_bar_add(lv_obj_t *bar, const char *label, bool selected, lv_event_cb_t cb,
                                void *user_data);

/* Select one chip. A nonzero duration enables the template selection motion. */
void ps_ui_m3_chip_bar_select(lv_obj_t *bar, uint32_t previous, uint32_t active, uint32_t duration);

lv_obj_t *ps_ui_m3_keyboard_create(lv_obj_t *parent, lv_obj_t *textarea);

/* Safe sliders send VALUE_CHANGED during motion and READY after a committed pointer gesture. */
lv_obj_t *ps_ui_m3_slider_safe_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value);
void ps_ui_m3_slider_animate_to(lv_obj_t *slider, int32_t target, uint32_t duration_ms);
bool ps_ui_m3_slider_is_animating(lv_obj_t *slider);
int32_t ps_ui_m3_slider_get_target(lv_obj_t *slider);

lv_obj_t *ps_ui_m3_ring_create(lv_obj_t *parent, int32_t size);
lv_obj_t *ps_ui_m3_ring_create_variant(lv_obj_t *parent, int32_t size, bool wavy);
void ps_ui_m3_ring_set_value(lv_obj_t *ring, int32_t percent);
void ps_ui_m3_ring_bind_value(lv_obj_t *ring, lv_subject_t *subject);
int32_t ps_ui_m3_ring_value(const lv_obj_t *ring);

lv_obj_t *ps_ui_m3_bar_create(lv_obj_t *parent);
void ps_ui_m3_bar_set_value(lv_obj_t *bar, int32_t percent);
int32_t ps_ui_m3_bar_value(const lv_obj_t *bar);

lv_obj_t *ps_ui_m3_wavy_progress_create(lv_obj_t *parent, int32_t percent);
void ps_ui_m3_wavy_progress_bind_value(lv_obj_t *obj, lv_subject_t *subject);
void ps_ui_m3_wavy_progress_set_value(lv_obj_t *obj, int32_t percent);
/* Pause wave motion on a linear indicator or a wavy ring. */
void ps_ui_m3_wavy_progress_set_paused(lv_obj_t *obj, bool paused);

lv_obj_t *ps_ui_m3_loading_indicator_create(lv_obj_t *parent, bool contained);

#ifdef __cplusplus
}
#endif

#endif /* PS_UI_INPUTS_H */
