/* Purpose: Private temperature dialog state and input callbacks. */
/* Ownership: Dialog owns state and timer. */
/* Threading: Single UI thread. */
/* Lifetime: State freed on dialog deletion. */
/* Related: m3e_modal_temp.c, m3e_modal_temp_hold.c. */
#ifndef M3E_MODAL_TEMP_INTERNAL_H
#define M3E_MODAL_TEMP_INTERNAL_H
#include "m3e/m3e_modal.h"
typedef struct {
    float value;
    float saved;
    char buf[8];
    int step;
    int hold_delta;
    lv_obj_t *display;
    lv_obj_t *state;
    lv_obj_t *apply;
    lv_timer_t *hold;
    m3e_temp_apply_cb_t on_apply;
    void *user_data;
} temp_state_t;

void m3e__temp_update_display(temp_state_t *st);
void m3e__temp_set_value(temp_state_t *st, float value);
void m3e__temp_release_hold(temp_state_t *st);
void m3e__temp_stepper_pressed(lv_event_t *e);
void m3e__temp_stepper_released(lv_event_t *e);
void m3e__temp_key_cb(lv_event_t *e);
void m3e__temp_preset_cb(lv_event_t *e);
void m3e__temp_step_cb(lv_event_t *e);
#endif
