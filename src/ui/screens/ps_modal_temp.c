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

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

const char *const PS_TEMP_PRESET_NAMES[6] = {"Off", "PLA", "TPU", "PETG", "ABS", "ASA"};
static const int PRESET_VALUES[3][6] = {
    {0, 205, 220, 240, 250, 255}, {0, 60, 50, 80, 100, 100}, {0, 40, 40, 40, 45, 45}};
static const int STEPS[3] = {1, 5, 10};

lv_obj_t *ps_temp_open_dialog;

static int heater_max(int heater) {
    return heater == 1
               ? (int)PS_INTENT_MAX_BED_C
               : (heater == 2 ? (int)PS_INTENT_MAX_CHAMBER_C : (int)PS_INTENT_MAX_TOOLHEAD_C);
}

static int heater_now(const temp_state *st, int heater) {
    return heater == 0   ? (int)st->model->snap.hotend.current_c
           : heater == 1 ? (int)st->model->snap.bed.current_c
                         : (int)st->model->snap.chamber.current_c;
}

static int heater_saved(const temp_state *st, int heater) {
    return heater == 0   ? (int)st->model->snap.hotend.target_c
           : heater == 1 ? (int)st->model->snap.bed.target_c
                         : (int)st->model->snap.chamber.target_c;
}

const char *ps_temp_heater_name(int heater) {
    return heater == 1 ? "Heated Bed" : (heater == 2 ? "Chamber" : "Toolhead");
}

static int preset_value(const temp_state *st, int preset) {
    return preset > 0 ? PRESET_VALUES[st->active][preset] : 0;
}

void ps_temp_paint(temp_state *st) {
    char text[64];
    int value = st->target[st->active];
    int saved = heater_saved(st, st->active);
    int now = heater_now(st, st->active);
    snprintf(text, sizeof(text), "%d °C", value);
    lv_label_set_text(st->readout, text);
    if (value != saved) {
        lv_label_set_text(st->state_label, "Unsaved target");
    } else if (saved <= 0) {
        lv_label_set_text(st->state_label, "Heater off");
    } else {
        if (now < saved - 2)
            snprintf(text, sizeof(text), "Heating - now %d °C", now);
        else if (now > saved + 2)
            snprintf(text, sizeof(text), "Cooling - now %d °C", now);
        else
            snprintf(text, sizeof(text), "At target - now %d °C", now);
        lv_label_set_text(st->state_label, text);
    }
    snprintf(text, sizeof(text), PS_UI_TR(temp_now_max), now, heater_max(st->active));
    lv_label_set_text(st->chip, text);
    if (value == saved)
        snprintf(text, sizeof(text), "%s", PS_UI_TR(apply));
    else
        snprintf(text, sizeof(text), PS_UI_TR(temp_apply_target), value);
    m3e_button_set_label(st->apply, text);
    lv_obj_set_state(st->apply, LV_STATE_DISABLED, value == saved);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *pill = st->pills[i];
        if (!pill)
            continue;
        m3e_style_apply_bg(pill,
                           i == st->active ? M3E_ROLE_PRIMARY_CONTAINER : M3E_ROLE_SURFACE_LOW);
        m3e_style_apply_outline(pill,
                                i == st->active ? M3E_ROLE_PRIMARY : M3E_ROLE_OUTLINE_VARIANT);
    }
    for (int i = 0; i < 3; i++)
        if (st->step_pills[i])
            m3e_style_apply_bg(st->step_pills[i], st->step == STEPS[i]
                                                      ? M3E_ROLE_SECONDARY_CONTAINER
                                                      : M3E_ROLE_SURFACE_LOW);
    for (int i = 0; i < 6; i++) {
        if (!st->preset_labels[i])
            continue;
        m3e_style_apply_bg(st->preset_boxes[i], preset_value(st, i) == value
                                                    ? M3E_ROLE_PRIMARY_CONTAINER
                                                    : M3E_ROLE_SURFACE_CONTAINER_HIGH);
        snprintf(text, sizeof(text), "%s %d°", PS_TEMP_PRESET_NAMES[i], preset_value(st, i));
        lv_label_set_text(st->preset_labels[i], text);
    }
}

static void set_target(temp_state *st, int value) {
    int max = heater_max(st->active);
    if (value < 0)
        value = 0;
    if (value > max)
        value = max;
    st->target[st->active] = value;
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
    m3e_modal_set_title(st->dialog, ps_temp_heater_name(heater));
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
    m3e_modal_close(lv_event_get_user_data(e));
}

void ps_temp_apply(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st || st->target[st->active] == heater_saved(st, st->active))
        return;
    (void)ps_ui_intent_submit(
        ps_intent_heater((ps_heater_target)st->active, (float)st->target[st->active]));
    m3e_modal_close(st->dialog);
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
