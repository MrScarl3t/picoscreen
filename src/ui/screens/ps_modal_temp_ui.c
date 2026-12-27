/*
 * Purpose: heater temperature dialog widgets: pills, steppers, presets, footer, entry.
 * Ownership: Creates widgets under the caller's layer; state owned by ps_modal_temp.c.
 * Threading: Single UI thread only.
 * Lifetime: LVGL-owned; state pointer stored on the dialog.
 * Related: ps_modal_temp.c, ps_modal_temp_internal.h, ps_ui_m3_modal_temp.c
 */
#include "ui/screens/ps_modal_temp_internal.h"
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

static void make_pill(lv_obj_t *parent, temp_state *st, int heater, const char *label,
                      int32_t height) {
    lv_obj_t *pill =
        ps_ui_m3_connected_group_add(parent, label, heater == st->active, ps_temp_pick_heater, st);
    lv_obj_set_flex_grow(pill, 1);
    lv_obj_set_width(pill, 0);
    lv_obj_set_height(pill, height);
    lv_obj_set_user_data(pill, (void *)(intptr_t)heater);
    st->pills[heater] = pill;
}

static void make_step(lv_obj_t *parent, temp_state *st, int value, int32_t height) {
    char text[8];
    snprintf(text, sizeof(text), "%d°", value);
    lv_obj_t *btn =
        ps_ui_m3_connected_group_add(parent, text, value == st->step, ps_temp_pick_step, st);
    lv_obj_set_flex_grow(btn, 1);
    lv_obj_set_width(btn, 0);
    lv_obj_set_height(btn, height);
    lv_obj_set_user_data(btn, (void *)(intptr_t)value);
    st->step_pills[value == 1 ? 0 : (value == 5 ? 1 : 2)] = btn;
}

static void make_preset(lv_obj_t *parent, temp_state *st, int index, int32_t height) {
    lv_obj_t *btn =
        ps_ui_action_button(parent, index == 0 ? PS_UI_TR(off) : PS_TEMP_PRESET_NAMES[index],
                            PS_UI_M3_BUTTON_STANDARD, false, ps_temp_pick_preset, st);
    ps_ui_compact_button(btn, height);
    lv_obj_set_width(btn, LV_PCT(31));
    lv_obj_t *label = lv_obj_get_child(btn, 0);
    ps_ui_text_center(label);
    ps_ui_m3_ptr(label, LV_STYLE_TEXT_FONT, ps_ui_m3_font_base(LV_MAX(12, ps_ui_m3_scale_px(12))),
                 0);
    lv_obj_set_user_data(btn, (void *)(intptr_t)index);
    st->preset_boxes[index] = btn;
    st->preset_labels[index] = label;
}

static void make_stepper(lv_obj_t *parent, temp_state *st, const char *text, int delta,
                         bool compact) {
    lv_obj_t *btn = ps_ui_m3_button_create(parent, text, PS_UI_M3_BUTTON_TONAL);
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
    (void)title;
    if (!ctx || !ctx->model || ps_temp_open_dialog)
        return;
    if (heater == PS_HEATER_BED && !(ctx->model->caps.flags & PS_CAP_HEATER_BED))
        return;
    if (heater == PS_HEATER_CHAMBER && !(ctx->model->caps.flags & PS_CAP_CHAMBER))
        return;
    if (heater != PS_HEATER_TOOLHEAD && heater != PS_HEATER_BED && heater != PS_HEATER_CHAMBER)
        return;
    bool compact = ps_ui_m3_tokens_compact();
    int32_t gap = compact ? 4 : 8;
    int32_t pill_h = compact ? 24 : 30;
    int32_t main_h = compact ? 82 : 112;
    lv_obj_t *dialog = ps_modal_open(parent, "Temperature");
    if (!dialog)
        return;
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, gap, gap);

    temp_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->model = ctx->model;
    st->active = (int)heater;
    st->step = 5;
    st->target[0] = (int)ctx->model->snap.hotend.target_c;
    st->target[1] = (int)ctx->model->snap.bed.target_c;
    st->target[2] = (int)ctx->model->snap.chamber.target_c;
    if (initial >= 0)
        st->target[st->active] = initial;
    if (!lv_obj_add_event_cb(dialog, ps_temp_free, LV_EVENT_DELETE, st)) {
        lv_free(st);
        ps_ui_m3_modal_close(dialog);
        return;
    }
    lv_obj_set_user_data(dialog, st);
    ps_temp_open_dialog = dialog;
    st->tick = ps_ui_timer_create(ps_temp_chip_tick, 500, st);

    lv_obj_t *head = ps_ui_m3_connected_group_create(body);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);
    make_pill(head, st, 0, "T0", pill_h);
    /* The snapshot exposes only one controllable toolhead heater. */
    for (int tool = 1; tool < 4; tool++) {
        char label[4];
        snprintf(label, sizeof(label), "T%d", tool);
        lv_obj_t *pill = ps_ui_m3_connected_group_add(head, label, false, NULL, NULL);
        lv_obj_set_flex_grow(pill, 1);
        lv_obj_set_width(pill, 0);
        lv_obj_set_height(pill, pill_h);
        lv_obj_set_state(pill, LV_STATE_DISABLED, true);
    }
    if (ctx->model->caps.flags & PS_CAP_HEATER_BED)
        make_pill(head, st, 1, "Bed", pill_h);
    if (ctx->model->caps.flags & PS_CAP_CHAMBER)
        make_pill(head, st, 2, "Chm", pill_h);
    lv_obj_t *main_row = ps_ui_row(body);
    lv_obj_set_size(main_row, LV_PCT(100), main_h);
    lv_obj_set_flex_align(main_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *left = ps_ui_col(main_row);
    lv_obj_set_size(left, LV_PCT(47), main_h);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(left, 0, compact ? 2 : gap, 0);

    lv_obj_t *readout_row = ps_ui_row(left);
    lv_obj_set_width(readout_row, LV_PCT(100));
    ps_ui_pad(readout_row, 0, 0, gap);
    make_stepper(readout_row, st, "-", -1, compact);
    st->readout =
        ps_ui_m3_label_create(readout_row, "0°C", PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_PRIMARY);
    lv_obj_set_flex_grow(st->readout, 1);
    lv_obj_set_width(st->readout, 0);
    ps_ui_text_center(st->readout);
    ps_ui_text_font(st->readout, compact ? ps_ui_m3_font_base(20) : ps_ui_m3_font_base(28));
    make_stepper(readout_row, st, "+", 1, compact);

    st->state_label = ps_ui_m3_label_create(left, "Heater off", PS_UI_M3_TEXT_MICRO,
                                            PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(st->state_label, LV_PCT(100));
    ps_ui_text_center(st->state_label);

    lv_obj_t *steps = ps_ui_m3_connected_group_create(left);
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

    st->slider = ps_ui_m3_slider_safe_create(body, 0, ps_temp_heater_max(st->active),
                                             st->target[st->active]);
    lv_obj_add_event_cb(st->slider, ps_temp_slider_changed, LV_EVENT_VALUE_CHANGED, st);
    lv_obj_add_event_cb(st->slider, ps_temp_slider_changed, LV_EVENT_READY, st);

    lv_obj_t *footer = ps_ui_m3_modal_footer(dialog);
    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_OUTLINED);
    st->apply = ps_modal_footer_button(dialog, PS_UI_TR(apply), PS_UI_M3_BUTTON_FILLED);
    lv_obj_set_height(cancel, compact ? 34 : 40);
    lv_obj_set_height(st->apply, compact ? 34 : 40);
    lv_obj_set_flex_grow(cancel, 1);
    lv_obj_set_flex_grow(st->apply, 1);
    lv_obj_add_event_cb(cancel, ps_temp_close, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(st->apply, ps_temp_apply, LV_EVENT_CLICKED, st);
    ps_temp_paint(st);
    ps_modal_finish(dialog);
}
