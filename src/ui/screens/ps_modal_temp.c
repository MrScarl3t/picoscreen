/*
 * Purpose: heater temperature dialog: heater pills, big readout, steppers, presets, apply.
 * Ownership: Creates widgets under the caller's layer; state freed with the modal.
 * Threading: Single UI thread only.
 * Lifetime: LVGL-owned; one state block freed on dialog delete, timers deleted with it.
 * Related: ps_modals.c, libs/m3e/m3e_modal.h, libs/m3e/m3e_modal_temp.c
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static const char *const PRESET_NAMES[] = {"Off", "PLA", "TPU", "PETG", "ABS", "ASA"};
static const int PRESET_VALUES[3][6] = {
    {0, 205, 220, 240, 250, 255}, {0, 60, 50, 80, 100, 100}, {0, 40, 40, 40, 45, 45}};
static const int STEPS[3] = {1, 5, 10};

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *readout;
    lv_obj_t *state_label;
    lv_obj_t *chip;
    lv_obj_t *apply;
    lv_obj_t *pills[3];
    lv_obj_t *step_pills[3];
    lv_obj_t *preset_boxes[6];
    lv_obj_t *preset_labels[6];
    const ps_ui_model *model;
    lv_timer_t *tick;
    lv_timer_t *hold;
    int active;
    int step;
    int target[3];
} temp_state;

static lv_obj_t *s_open;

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

static const char *heater_name(int heater) {
    return heater == 1 ? "Heated Bed" : (heater == 2 ? "Chamber" : "Toolhead");
}

static int preset_value(const temp_state *st, int preset) {
    return preset > 0 ? PRESET_VALUES[st->active][preset] : 0;
}

static void paint(temp_state *st) {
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
    snprintf(text, sizeof(text), "Now %d° / Max %d°", now, heater_max(st->active));
    lv_label_set_text(st->chip, text);
    snprintf(text, sizeof(text), value == saved ? "Done" : "Apply %d°C", value);
    m3e_button_set_label(st->apply, text);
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
        snprintf(text, sizeof(text), "%s %d°", PRESET_NAMES[i], preset_value(st, i));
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
    paint(st);
}

static void chip_tick(lv_timer_t *timer) {
    temp_state *st = timer ? lv_timer_get_user_data(timer) : NULL;
    if (st)
        paint(st);
}

static void release_hold(temp_state *st) {
    if (st && st->hold) {
        lv_timer_delete(st->hold);
        st->hold = NULL;
    }
}

static void hold_tick(lv_timer_t *timer) {
    temp_state *st = lv_timer_get_user_data(timer);
    if (st)
        set_target(st, st->target[st->active] + st->step);
}

static void stepper_pressed(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    int delta = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    set_target(st, st->target[st->active] + delta);
    release_hold(st);
    st->hold = lv_timer_create(hold_tick, 85, st);
}

static void stepper_released(lv_event_t *e) {
    release_hold(lv_event_get_user_data(e));
}

static void select_pill(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    int heater = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    if (!st || heater < 0 || heater > 2 || heater == st->active)
        return;
    release_hold(st);
    st->active = heater;
    m3e_modal_set_title(st->dialog, heater_name(heater));
    paint(st);
}

static void select_step(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    st->step = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    paint(st);
}

static void select_preset(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    int preset = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    set_target(st, preset_value(st, preset));
}

static void close_dialog(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void apply_dialog(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    (void)ps_ui_intent_submit(
        ps_intent_heater((ps_heater_target)st->active, (float)st->target[st->active]));
    ps_toast(ps_ui_layer(), "Heater target sent");
    m3e_modal_close(st->dialog);
}

static void free_on_delete(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (st) {
        release_hold(st);
        if (st->tick)
            lv_timer_delete(st->tick);
        lv_free(st);
    }
    s_open = NULL;
}

static void make_pill(lv_obj_t *parent, temp_state *st, int heater, const char *label,
                      m3e_role_t dot, int32_t height) {
    lv_obj_t *pill = ps_ui_flat_box(parent, height, M3E_ROLE_SURFACE_LOW, true);
    lv_obj_set_flex_grow(pill, 1);
    lv_obj_set_width(pill, 0);
    ps_ui_pad(pill, 0, 0, 3);
    ps_ui_dot(pill, dot, 6);
    lv_obj_t *text = m3e_label_create(pill, label, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(text, &lv_font_montserrat_10);
    lv_obj_set_user_data(pill, (void *)(intptr_t)heater);
    lv_obj_set_ext_click_area(pill, 4);
    lv_obj_add_event_cb(pill, select_pill, LV_EVENT_CLICKED, st);
    st->pills[heater] = pill;
}

static void make_step(lv_obj_t *parent, temp_state *st, int value, int32_t height) {
    lv_obj_t *btn = ps_ui_flat_box(parent, height, M3E_ROLE_SURFACE_LOW, false);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_width(btn, 0);
    char text[8];
    snprintf(text, sizeof(text), "%d°", value);
    lv_obj_t *label = m3e_label_create(btn, text, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
    ps_ui_text_center(label);
    lv_obj_set_user_data(btn, (void *)(intptr_t)value);
    lv_obj_add_event_cb(btn, select_step, LV_EVENT_CLICKED, st);
    st->step_pills[value == 1 ? 0 : (value == 5 ? 1 : 2)] = btn;
}

static void make_preset(lv_obj_t *parent, temp_state *st, int index, int32_t height) {
    lv_obj_t *btn = ps_ui_flat_box(parent, height, M3E_ROLE_SURFACE_CONTAINER_HIGH, false);
    lv_obj_set_width(btn, LV_PCT(31));
    lv_obj_t *label =
        m3e_label_create(btn, PRESET_NAMES[index], M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
    ps_ui_text_center(label);
    lv_obj_set_user_data(btn, (void *)(intptr_t)index);
    lv_obj_add_event_cb(btn, select_preset, LV_EVENT_CLICKED, st);
    st->preset_boxes[index] = btn;
    st->preset_labels[index] = label;
}

static void make_stepper(lv_obj_t *parent, temp_state *st, const char *text, int delta,
                         bool compact) {
    lv_obj_t *btn = m3e_button_create(parent, text, M3E_BUTTON_TONAL);
    int32_t size = compact ? 30 : 38;
    ps_ui_compact_button(btn, size);
    lv_obj_set_ext_click_area(btn, 6);
    lv_obj_set_user_data(btn, (void *)(intptr_t)delta);
    lv_obj_add_event_cb(btn, stepper_pressed, LV_EVENT_PRESSED, st);
    lv_obj_add_event_cb(btn, stepper_released, LV_EVENT_RELEASED, st);
    lv_obj_add_event_cb(btn, stepper_released, LV_EVENT_PRESS_LOST, st);
}

void ps_modal_temp(lv_obj_t *parent, const ps_ui_ctx *ctx, const char *title,
                   ps_heater_target heater, int initial) {
    if (!ctx || !ctx->model || s_open)
        return;
    bool compact = m3e_tokens_compact();
    int32_t gap = compact ? 4 : 8;
    int32_t pill_h = compact ? 24 : 30;
    int32_t main_h = compact ? 84 : 112;
    lv_obj_t *dialog = ps_modal_open(parent, title ? title : "Temperature");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, gap, gap);

    temp_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->model = ctx->model;
    st->active = (int)heater;
    st->step = 5;
    if (st->active == 1 && !(ctx->model->caps.flags & PS_CAP_HEATER_BED))
        st->active = 0;
    if (st->active == 2 && !(ctx->model->caps.flags & PS_CAP_CHAMBER))
        st->active = 0;
    st->target[0] = (int)ctx->model->snap.hotend.target_c;
    st->target[1] = (int)ctx->model->snap.bed.target_c;
    st->target[2] = (int)ctx->model->snap.chamber.target_c;
    st->target[st->active] = initial;
    lv_obj_set_user_data(dialog, st);
    lv_obj_add_event_cb(dialog, free_on_delete, LV_EVENT_DELETE, st);
    s_open = dialog;
    st->tick = lv_timer_create(chip_tick, 500, st);
    m3e_modal_set_title(dialog, heater_name(st->active));

    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_size(head, LV_PCT(100), pill_h);
    ps_ui_pad(head, 0, 0, 3);
    make_pill(head, st, 0, "T0", M3E_ROLE_ERROR, pill_h);
    if (ctx->model->caps.flags & PS_CAP_HEATER_BED)
        make_pill(head, st, 1, "Bed", M3E_ROLE_PRIMARY, pill_h);
    if (ctx->model->caps.flags & PS_CAP_CHAMBER)
        make_pill(head, st, 2, "Chm", M3E_ROLE_TERTIARY, pill_h);
    st->chip = ps_ui_chip(head, "", M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER);
    ps_ui_text_font(st->chip, &lv_font_montserrat_10);

    lv_obj_t *main_row = ps_ui_row(body);
    lv_obj_set_size(main_row, LV_PCT(100), main_h);
    lv_obj_set_flex_align(main_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *left = ps_ui_col(main_row);
    lv_obj_set_size(left, LV_PCT(47), main_h);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *readout_row = ps_ui_row(left);
    lv_obj_set_width(readout_row, LV_PCT(100));
    ps_ui_pad(readout_row, 0, 0, gap);
    make_stepper(readout_row, st, "-", -1, compact);
    st->readout = m3e_label_create(readout_row, "0 °C", M3E_TEXT_TITLE, M3E_ROLE_PRIMARY);
    lv_obj_set_flex_grow(st->readout, 1);
    lv_obj_set_width(st->readout, 0);
    ps_ui_text_center(st->readout);
    ps_ui_text_font(st->readout, compact ? &lv_font_montserrat_20 : &lv_font_montserrat_28);
    make_stepper(readout_row, st, "+", 1, compact);

    st->state_label =
        m3e_label_create(left, "Heater off", M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(st->state_label, LV_PCT(100));
    ps_ui_text_center(st->state_label);

    lv_obj_t *steps = ps_ui_row(left);
    lv_obj_set_width(steps, LV_PCT(100));
    ps_ui_pad(steps, 0, 0, gap);
    make_step(steps, st, 1, compact ? 20 : 24);
    make_step(steps, st, 5, compact ? 20 : 24);
    make_step(steps, st, 10, compact ? 20 : 24);

    lv_obj_t *presets = ps_ui_col(main_row);
    lv_obj_set_size(presets, LV_PCT(50), main_h);
    lv_obj_set_flex_flow(presets, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(presets, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(presets, 0, gap, 0);
    for (int i = 0; i < 6; i++)
        make_preset(presets, st, i, compact ? 32 : 44);

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_t *cancel = ps_modal_footer_button(dialog, "Cancel", M3E_BUTTON_TEXT);
    st->apply = ps_modal_footer_button(dialog, "Done", M3E_BUTTON_FILLED);
    lv_obj_set_flex_grow(st->apply, 1);
    lv_obj_add_event_cb(cancel, close_dialog, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(st->apply, apply_dialog, LV_EVENT_CLICKED, st);
    paint(st);
    ps_modal_finish(dialog);
}
