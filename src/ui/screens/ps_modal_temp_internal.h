/*
 * Purpose: private shared state for the heater temperature dialog (logic + view files).
 * Ownership: defined in ps_modal_temp.c, allocated per open dialog.
 * Threading: Single UI thread only.
 * Lifetime: lv_free'd on dialog delete; do not retain pointers.
 * Related: ps_modal_temp.c (logic), ps_modal_temp_ui.c (widgets)
 */
#ifndef PS_MODAL_TEMP_INTERNAL_H
#define PS_MODAL_TEMP_INTERNAL_H

#include <stdbool.h>

#include "m3e/m3e.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"

extern const char *const PS_TEMP_PRESET_NAMES[6];
extern lv_obj_t *ps_temp_open_dialog;

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *readout;
    lv_obj_t *state_label;
    lv_obj_t *chip;
    lv_obj_t *apply;
    lv_obj_t *slider;
    bool syncing_slider;
    lv_obj_t *pills[3];
    lv_obj_t *step_pills[3];
    lv_obj_t *preset_boxes[6];
    lv_obj_t *preset_labels[6];
    const ps_ui_model *model;
    lv_timer_t *tick;
    lv_timer_t *hold;
    int active;
    int step;
    int hold_delta;
    int target[3];
} temp_state;

const char *ps_temp_heater_name(int heater);
int ps_temp_heater_max(int heater);
void ps_temp_slider_changed(lv_event_t *event);
void ps_temp_paint(temp_state *st);
void ps_temp_chip_tick(lv_timer_t *timer);
void ps_temp_pick_heater(lv_event_t *e);
void ps_temp_pick_step(lv_event_t *e);
void ps_temp_pick_preset(lv_event_t *e);
void ps_temp_step_hold(lv_event_t *e);
void ps_temp_step_release(lv_event_t *e);
void ps_temp_close(lv_event_t *e);
void ps_temp_apply(lv_event_t *e);
void ps_temp_free(lv_event_t *e);

#endif
