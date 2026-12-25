/*
 * Purpose: heater temperature dialog logic: heater model, readout text, timers, apply.
 * Ownership: Creates no widgets except via ps_modal_temp_ui.c; state freed with the modal.
 * Threading: Single UI thread only.
 * Lifetime: LVGL-owned; one state block freed on dialog delete, timers deleted with it.
 * Related: ps_modal_temp_ui.c, ps_modal_temp_internal.h
 */
#include "ui/screens/ps_modal_temp_internal.h"
#include "ui/screens/ps_modals.h"

#include <stdio.h>

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

const char *const PS_TEMP_PRESET_NAMES[6] = {"Off", "PLA", "TPU", "PETG", "ABS", "ASA"};
static const int PRESET_VALUES[3][6] = {
    {0, 205, 220, 240, 250, 255}, {0, 60, 50, 80, 100, 100}, {0, 40, 40, 40, 45, 45}};
static const int STEPS[3] = {1, 5, 10};

lv_obj_t *ps_temp_open_dialog;

int ps_temp_heater_max(int heater) {
    return heater == 1
               ? (int)PS_INTENT_MAX_BED_C
               : (heater == 2 ? (int)PS_INTENT_MAX_CHAMBER_C : (int)PS_INTENT_MAX_TOOLHEAD_C);
}

static const ps_heater_state *heater_sensor(const temp_state *st, int heater) {
    return heater == 0   ? &st->model->snap.hotend
           : heater == 1 ? &st->model->snap.bed
                         : &st->model->snap.chamber;
}

static int heater_saved(const temp_state *st, int heater) {
    return heater == 0   ? (int)st->model->snap.hotend.target_c
           : heater == 1 ? (int)st->model->snap.bed.target_c
                         : (int)st->model->snap.chamber.target_c;
}

static int preset_value(const temp_state *st, int preset) {
    return preset > 0 ? PRESET_VALUES[st->active][preset] : 0;
}

void ps_temp_paint(temp_state *st) {
    char text[64];
    int value = st->target[st->active];
    int saved = heater_saved(st, st->active);
    const ps_heater_state *sensor = heater_sensor(st, st->active);
    snprintf(text, sizeof(text), "%d °C", value);
    lv_label_set_text(st->readout, text);
    if (sensor->present)
        snprintf(text, sizeof(text), PS_UI_TR(temp_now_format), (int)sensor->current_c);
    else
        snprintf(text, sizeof(text), "%s", PS_UI_TR(temp_now_unknown));
    lv_label_set_text(st->state_label, text);
    if (value == saved)
        snprintf(text, sizeof(text), "%s", PS_UI_TR(apply));
    else
        snprintf(text, sizeof(text), PS_UI_TR(temp_apply_target), value);
    ps_ui_m3_button_set_label(st->apply, text);
    lv_obj_set_state(st->apply, LV_STATE_DISABLED, value == saved);
    lv_obj_t *selected = st->pills[st->active];
    if (selected && !ps_ui_m3_button_get_checked(selected))
        ps_ui_m3_connected_group_select(lv_obj_get_parent(selected), lv_obj_get_index(selected),
                                        true);
    for (int i = 0; i < 3; i++) {
        selected = st->step_pills[i];
        if (selected && st->step == STEPS[i] && !ps_ui_m3_button_get_checked(selected))
            ps_ui_m3_connected_group_select(lv_obj_get_parent(selected), (uint32_t)i, true);
    }
    for (int i = 0; i < 6; i++) {
        if (!st->preset_labels[i])
            continue;
        ps_ui_m3_button_set_checked(st->preset_boxes[i], preset_value(st, i) == value);
        snprintf(text, sizeof(text), "%s %d °", i == 0 ? PS_UI_TR(off) : PS_TEMP_PRESET_NAMES[i],
                 preset_value(st, i));
        lv_label_set_text(st->preset_labels[i], text);
    }
}

static void set_target(temp_state *st, int value) {
    int max = ps_temp_heater_max(st->active);
    if (value < 0)
        value = 0;
    if (value > max)
        value = max;
    st->target[st->active] = value;
    ps_ui_m3_slider_animate_to(st->slider, value, 240);
    ps_temp_paint(st);
}

void ps_temp_slider_changed(lv_event_t *event) {
    temp_state *st = lv_event_get_user_data(event);
    if (!st || st->syncing_slider ||
        (lv_event_get_code(event) != LV_EVENT_READY && ps_ui_m3_slider_is_animating(st->slider)))
        return;
    st->target[st->active] = ps_ui_m3_slider_get_value(st->slider);
    ps_temp_paint(st);
}

void ps_temp_chip_tick(lv_timer_t *timer) {
    temp_state *st = timer ? lv_timer_get_user_data(timer) : NULL;
    if (st)
        ps_temp_paint(st);
}

static void release_hold(temp_state *st) {
    if (st && st->hold) {
        ps_ui_timer_delete(st->hold);
        st->hold = NULL;
    }
}

static void hold_tick(lv_timer_t *timer) {
    temp_state *st = lv_timer_get_user_data(timer);
    if (st)
        set_target(st, st->target[st->active] + st->hold_delta);
}

void ps_temp_step_hold(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    int delta = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    release_hold(st);
    st->hold_delta = delta * st->step;
    set_target(st, st->target[st->active] + st->hold_delta);
    st->hold = ps_ui_timer_create(hold_tick, 85, st);
}

void ps_temp_step_release(lv_event_t *e) {
    release_hold(lv_event_get_user_data(e));
}

void ps_temp_pick_heater(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    int heater = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    if (!st || heater < 0 || heater > 2 || heater == st->active)
        return;
    release_hold(st);
    st->active = heater;
    st->syncing_slider = true;
    lv_slider_set_range(st->slider, 0, ps_temp_heater_max(heater));
    ps_ui_m3_slider_animate_to(st->slider, st->target[heater], 0);
    st->syncing_slider = false;
    ps_temp_paint(st);
}

void ps_temp_pick_step(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    st->step = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    ps_temp_paint(st);
}

void ps_temp_pick_preset(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    int preset = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    set_target(st, preset_value(st, preset));
}

void ps_temp_close(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

void ps_temp_apply(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    int target = ps_ui_m3_slider_get_target(st->slider);
    if (target == heater_saved(st, st->active))
        return;
    (void)ps_ui_intent_submit(ps_intent_heater((ps_heater_target)st->active, (float)target));
    ps_ui_m3_modal_close(st->dialog);
}

void ps_temp_free(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (st) {
        release_hold(st);
        if (st->tick)
            ps_ui_timer_delete(st->tick);
        lv_free(st);
    }
    ps_temp_open_dialog = NULL;
}
