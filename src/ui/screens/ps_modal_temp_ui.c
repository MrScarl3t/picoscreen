/*
 * Purpose: heater temperature dialog widgets: pills, steppers, presets, footer, entry.
 * Ownership: Creates widgets under the caller's layer; state owned by ps_modal_temp.c.
 * Threading: Single UI thread only.
 * Lifetime: LVGL-owned; state pointer stored on the dialog.
 * Related: ps_modal_temp.c, ps_modal_temp_internal.h, m3e_modal_temp.c
 */
#include "ui/screens/ps_modal_temp_internal.h"
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static void make_pill(lv_obj_t *parent, temp_state *st, int heater, const char *label,
                      m3e_role_t dot, int32_t height) {
    lv_obj_t *pill = m3e_chip_bar_add(parent, label, heater == st->active, ps_temp_pick_heater, st);
    lv_obj_set_checkable(pill, false);
    lv_obj_set_flex_grow(pill, 1);
    lv_obj_set_width(pill, 0);
    ps_ui_min_height(pill, 0);
    lv_obj_set_height(pill, height);
    ps_ui_pad(pill, 0, 0, 3);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *text = lv_obj_get_child(pill, 0);
    ps_ui_text_font(text, &lv_font_montserrat_10);
    ps_ui_dot(pill, dot, 6);
    lv_obj_set_user_data(pill, (void *)(intptr_t)heater);
    lv_obj_set_ext_click_area(pill, 4);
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
    lv_obj_add_event_cb(btn, ps_temp_pick_step, LV_EVENT_CLICKED, st);
    st->step_pills[value == 1 ? 0 : (value == 5 ? 1 : 2)] = btn;
}

static void make_preset(lv_obj_t *parent, temp_state *st, int index, int32_t height) {
    lv_obj_t *btn = ps_ui_flat_box(parent, height, M3E_ROLE_SURFACE_CONTAINER_HIGH, false);
    lv_obj_set_width(btn, LV_PCT(31));
    lv_obj_t *label =
        m3e_label_create(btn, PS_TEMP_PRESET_NAMES[index], M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
    ps_ui_text_center(label);
    lv_obj_set_user_data(btn, (void *)(intptr_t)index);
    lv_obj_add_event_cb(btn, ps_temp_pick_preset, LV_EVENT_CLICKED, st);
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
    lv_obj_add_event_cb(btn, ps_temp_step_hold, LV_EVENT_PRESSED, st);
    lv_obj_add_event_cb(btn, ps_temp_step_release, LV_EVENT_RELEASED, st);
    lv_obj_add_event_cb(btn, ps_temp_step_release, LV_EVENT_PRESS_LOST, st);
}

void ps_modal_temp(lv_obj_t *parent, const ps_ui_ctx *ctx, const char *title,
                   ps_heater_target heater, int initial) {
    if (!ctx || !ctx->model || ps_temp_open_dialog)
        return;
    bool compact = m3e_tokens_compact();
    int32_t gap = compact ? 4 : 8;
    int32_t pill_h = compact ? 24 : 30;
    int32_t main_h = compact ? 92 : 124;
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
    if (initial >= 0)
        st->target[st->active] = initial;
    if (!lv_obj_add_event_cb(dialog, ps_temp_free, LV_EVENT_DELETE, st)) {
        lv_free(st);
        m3e_modal_close(dialog);
        return;
    }
    lv_obj_set_user_data(dialog, st);
    ps_temp_open_dialog = dialog;
    st->tick = ps_ui_timer_create(ps_temp_chip_tick, 500, st);
    m3e_modal_set_title(dialog, ps_temp_heater_name(st->active));

    lv_obj_t *head = m3e_chip_bar_create(body);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
    make_pill(head, st, 0, "T0", M3E_ROLE_ERROR, pill_h);
    if (ctx->model->caps.flags & PS_CAP_HEATER_BED)
        make_pill(head, st, 1, "Bed", M3E_ROLE_PRIMARY, pill_h);
    if (ctx->model->caps.flags & PS_CAP_CHAMBER)
        make_pill(head, st, 2, "Chm", M3E_ROLE_TERTIARY, pill_h);
    /* Keep the live Now/Max readout out of the heater selector row so it cannot
     * collide with the Chamber pill on compact displays. */
    lv_obj_t *status = ps_ui_row(body);
    lv_obj_set_width(status, LV_PCT(100));
    ps_ui_pad(status, 0, 0, gap);
    st->chip =
        ps_ui_chip(status, "", M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER);
    ps_ui_text_font(st->chip, &lv_font_montserrat_10);

    lv_obj_t *main_row = ps_ui_row(body);
    lv_obj_set_size(main_row, LV_PCT(100), main_h);
    lv_obj_set_flex_align(main_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *left = ps_ui_col(main_row);
    lv_obj_set_size(left, LV_PCT(47), main_h);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(left, 0, gap, 0);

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
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), M3E_BUTTON_OUTLINED);
    st->apply = ps_modal_footer_button(dialog, PS_UI_TR(apply), M3E_BUTTON_FILLED);
    lv_obj_set_height(cancel, compact ? 34 : 40);
    lv_obj_set_height(st->apply, compact ? 34 : 40);
    lv_obj_set_flex_grow(cancel, 1);
    lv_obj_set_flex_grow(st->apply, 1);
    lv_obj_add_event_cb(cancel, ps_temp_close, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(st->apply, ps_temp_apply, LV_EVENT_CLICKED, st);
    ps_temp_paint(st);
    ps_modal_finish(dialog);
}
