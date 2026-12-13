/*
 * Purpose: Split temperature dialog built from m3e tokens and custom flat controls.
 * Ownership: Each dialog owns its subtree; callback state is freed on delete.
 * Threading: Single UI thread only.
 * Lifetime: Objects delete on close; no heap survives the dialog.
 * Related: ui/screens/ps_modals_actions.c, libs/m3e/m3e_modal.h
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
static const int PRESET_NOZZLE[] = {0, 205, 220, 240, 250, 255};
static const int PRESET_BED[] = {0, 60, 50, 80, 100, 100};

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *readout;
    lv_obj_t *status;
    lv_obj_t *chip;
    lv_obj_t *pills[3];
    lv_obj_t *presets[6];
    lv_obj_t *apply_label;
    lv_obj_t *step_parent;
    const ps_ui_model *model;
    int active;
    int step;
    int preset;
    int target[3];
} temp_state;

static void free_on_delete(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}
static int temp_max(int i) {
    return i == 1 ? (int)PS_INTENT_MAX_BED_C
                  : (i == 2 ? (int)PS_INTENT_MAX_CHAMBER_C : (int)PS_INTENT_MAX_TOOLHEAD_C);
}
static lv_obj_t *soft_box(lv_obj_t *parent, int32_t w, int32_t h, m3e_role_t bg,
                          m3e_role_t border) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_width(box, w);
    lv_obj_set_height(box, h);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, 0, 0);
    m3e_style_apply_bg(box, bg);
    if (border != M3E_ROLE_COUNT)
        m3e_style_apply_outline(box, border);
    m3e_style_apply_shape(box, M3E_SHAPE_MD);
    return box;
}
static lv_obj_t *soft_label(lv_obj_t *parent, const char *text, m3e_role_t fg, int32_t font) {
    lv_obj_t *label = m3e_label_create(parent, text, M3E_TEXT_LABEL, fg);
    ps_ui_text_font(label, font == 10 ? &lv_font_montserrat_10 : &lv_font_montserrat_20);
    return label;
}
static void preset_paint(temp_state *st) {
    for (int i = 0; i < 6; i++) {
        lv_obj_t *box = st->presets[i];
        if (!box)
            continue;
        lv_obj_remove_style(box, m3e_bg_style(M3E_ROLE_PRIMARY_CONTAINER), 0);
        lv_obj_remove_style(box, m3e_bg_style(M3E_ROLE_SURFACE_CONTAINER_HIGH), 0);
        lv_obj_remove_style(box, m3e_outline_style(M3E_ROLE_PRIMARY), 0);
        lv_obj_remove_style(box, m3e_outline_style(M3E_ROLE_OUTLINE_VARIANT), 0);
        if (i == st->preset) {
            m3e_style_apply_bg(box, M3E_ROLE_PRIMARY_CONTAINER);
            m3e_style_apply_outline(box, M3E_ROLE_PRIMARY);
        } else {
            m3e_style_apply_bg(box, M3E_ROLE_SURFACE_CONTAINER_HIGH);
            m3e_style_apply_outline(box, M3E_ROLE_OUTLINE_VARIANT);
        }
        m3e_style_apply_shape(box, M3E_SHAPE_MD);
    }
}
static void temp_paint(temp_state *st) {
    char text[48];
    for (int i = 0; i < 3; i++) {
        lv_obj_t *pill = st->pills[i];
        if (!pill)
            continue;
        lv_obj_remove_style(pill, m3e_bg_style(M3E_ROLE_PRIMARY_CONTAINER), 0);
        lv_obj_remove_style(pill, m3e_bg_style(M3E_ROLE_SURFACE_LOW), 0);
        lv_obj_remove_style(pill, m3e_outline_style(M3E_ROLE_PRIMARY), 0);
        if (i == st->active) {
            m3e_style_apply_bg(pill, M3E_ROLE_PRIMARY_CONTAINER);
            m3e_style_apply_outline(pill, M3E_ROLE_PRIMARY);
        } else {
            m3e_style_apply_bg(pill, M3E_ROLE_SURFACE_LOW);
        }
        m3e_style_apply_shape(pill, M3E_SHAPE_FULL);
    }
    snprintf(text, sizeof(text), "%d°C", st->target[st->active]);
    lv_label_set_text(st->readout, text);
    lv_label_set_text(st->status, st->target[st->active] > 0 ? "Active target" : "Off");
    int now = (int)(st->active == 0   ? st->model->snap.hotend.current_c
                    : st->active == 1 ? st->model->snap.bed.current_c
                                      : st->model->snap.chamber.current_c);
    snprintf(text, sizeof(text), "Now %d°C - Max %d°", now, temp_max(st->active));
    lv_label_set_text(st->chip, text);
    snprintf(text, sizeof(text), "Apply %d °C", st->target[st->active]);
    lv_label_set_text(st->apply_label, text);
    int active_step = st->step == 1 ? 0 : (st->step == 5 ? 1 : 2);
    for (int i = 0; i < 3; i++)
        m3e_button_set_checked(lv_obj_get_child(st->step_parent, i), i == active_step);
    preset_paint(st);
}
static void temp_step(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    st->step = (int)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    temp_paint(st);
}
static void temp_adjust(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    int dir = (int)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    int value = st->target[st->active] + dir * st->step;
    if (value < 0)
        value = 0;
    if (value > temp_max(st->active))
        value = temp_max(st->active);
    st->target[st->active] = value;
    temp_paint(st);
}
static void temp_select(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    for (int i = 0; i < 3; i++)
        if (st->pills[i] == lv_event_get_current_target(e))
            st->active = i;
    temp_paint(st);
}

static void temp_close(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void temp_apply(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(
        ps_intent_heater((ps_heater_target)st->active, (float)st->target[st->active]));
    ps_toast(ps_ui_layer(), "Heater target sent");
    m3e_modal_close(st->dialog);
}

static void preset_clicked(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    int preset = (int)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    st->preset = preset;
    st->target[0] = PRESET_NOZZLE[preset];
    st->target[1] = PRESET_BED[preset];
    st->target[2] = preset == 0 ? 0 : 40;
    (void)ps_ui_intent_submit(ps_intent_heater(PS_HEATER_TOOLHEAD, (float)PRESET_NOZZLE[preset]));
    (void)ps_ui_intent_submit(ps_intent_heater(PS_HEATER_BED, (float)PRESET_BED[preset]));
    if (st->pills[2])
        (void)ps_ui_intent_submit(ps_intent_heater(PS_HEATER_CHAMBER, preset == 0 ? 0.0f : 40.0f));
    temp_paint(st);
    ps_toast(ps_ui_layer(), "Preset sent to heaters");
}

static lv_obj_t *temp_pill(lv_obj_t *parent, temp_state *st, int index, const char *label,
                           m3e_role_t dot) {
    lv_obj_t *pill = soft_box(parent, 0, 26, M3E_ROLE_SURFACE_LOW, M3E_ROLE_COUNT);
    lv_obj_set_flex_grow(pill, 1);
    lv_obj_set_width(pill, 0);
    ps_ui_pad(pill, 0, 0, 3);
    ps_ui_dot(pill, dot, 6);
    soft_label(pill, label, M3E_ROLE_ON_SURFACE, 10);
    lv_obj_add_event_cb(pill, temp_select, LV_EVENT_CLICKED, st);
    st->pills[index] = pill;
    return pill;
}

void ps_modal_temp(lv_obj_t *parent, const ps_ui_ctx *ctx, const char *title, int initial) {
    lv_obj_t *dialog = m3e_modal_create(parent, "");
    lv_obj_set_width(dialog, LV_PCT(96));
    ps_ui_pad(dialog, 7, 4, 4);
    m3e_style_apply_shape(dialog, M3E_SHAPE_LG);
    lv_obj_set_hidden(lv_obj_get_child(dialog, 0), true);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(body, 0, 4, 0);

    temp_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->model = ctx->model;
    st->step = 5;
    st->preset = 1;
    st->target[0] = (int)ctx->model->snap.hotend.target_c;
    st->target[1] = (int)ctx->model->snap.bed.target_c;
    st->target[2] = (int)ctx->model->snap.chamber.target_c;
    lv_obj_add_event_cb(dialog, free_on_delete, LV_EVENT_DELETE, st);
    st->active = title && strcmp(title, "Bed") == 0 ? 1 : title && strstr(title, "hamber") ? 2 : 0;
    st->target[st->active] = initial;

    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_size(head, LV_PCT(100), 26);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    (void)m3e_label_create(head, title ? title : "Temperature", M3E_TEXT_CAPTION,
                           M3E_ROLE_ON_SURFACE);
    st->chip = ps_ui_chip(head, "", M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER);
    ps_ui_text_font(st->chip, &lv_font_montserrat_10);
    lv_obj_t *close = m3e_button_create(head, LV_SYMBOL_CLOSE, M3E_BUTTON_TEXT);
    ps_ui_compact_button(close, 28);
    lv_obj_add_event_cb(close, temp_close, LV_EVENT_CLICKED, dialog);

    lv_obj_t *pills = ps_ui_row(body);
    lv_obj_set_width(pills, LV_PCT(100));
    ps_ui_pad(pills, 0, 0, 3);
    temp_pill(pills, st, 0, "T0", M3E_ROLE_ERROR);
    if (ctx->model->caps.flags & PS_CAP_HEATER_BED)
        temp_pill(pills, st, 1, "Bed", M3E_ROLE_PRIMARY);
    if (ctx->model->caps.flags & PS_CAP_CHAMBER)
        temp_pill(pills, st, 2, "Chm", M3E_ROLE_TERTIARY);

    lv_obj_t *split = ps_ui_row(body);
    lv_obj_set_size(split, LV_PCT(100), 96);
    ps_ui_pad(split, 0, 0, 4);
    lv_obj_t *left = ps_ui_col(split);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_set_width(left, 0);
    ps_ui_pad(left, 0, 4, 0);
    lv_obj_t *stepper = ps_ui_row(left);
    lv_obj_set_size(stepper, LV_PCT(100), 56);
    for (int i = 0; i < 2; i++) {
        lv_obj_t *btn = soft_box(stepper, 64, 56, M3E_ROLE_SURFACE_LOW, M3E_ROLE_OUTLINE_VARIANT);
        soft_label(btn, i == 0 ? "-" : "+", M3E_ROLE_ON_SURFACE, 20);
        lv_obj_set_user_data(btn, (void *)(uintptr_t)(i == 0 ? -1 : 1));
        lv_obj_add_event_cb(btn, temp_adjust, LV_EVENT_CLICKED, st);
    }
    lv_obj_t *readout = soft_box(stepper, 0, 56, M3E_ROLE_SURFACE_LOW, M3E_ROLE_COUNT);
    lv_obj_set_flex_grow(readout, 1);
    lv_obj_set_width(readout, 0);
    lv_obj_set_flex_flow(readout, LV_FLEX_FLOW_COLUMN);
    st->readout = m3e_label_create(readout, "0°C", M3E_TEXT_HEADLINE, M3E_ROLE_PRIMARY);
    st->status = soft_label(readout, "", M3E_ROLE_ON_SURFACE_VARIANT, 10);

    lv_obj_t *steps = ps_ui_row(left);
    lv_obj_set_size(steps, LV_PCT(100), 26);
    st->step_parent = steps;
    const char *step_names[] = {"1°", "5°", "10°"};
    const int step_values[] = {1, 5, 10};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = m3e_button_create(steps, step_names[i], M3E_BUTTON_OUTLINED);
        ps_ui_dense(btn);
        lv_obj_set_height(btn, 26);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_width(btn, 0);
        lv_obj_set_user_data(btn, (void *)(uintptr_t)step_values[i]);
        ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(btn, 9);
        lv_obj_add_event_cb(btn, temp_step, LV_EVENT_CLICKED, st);
    }

    lv_obj_t *presets = lv_obj_create(split);
    lv_obj_set_size(presets, 148, LV_PCT(100));
    lv_obj_set_flex_flow(presets, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(presets, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_transparent(presets);
    ps_ui_pad(presets, 0, 3, 3);
    for (int i = 0; i < 6; i++) {
        lv_obj_t *btn = soft_box(presets, LV_PCT(48), 28, M3E_ROLE_SURFACE_CONTAINER_HIGH,
                                 M3E_ROLE_OUTLINE_VARIANT);
        char text[24];
        snprintf(text, sizeof(text), "%s %d°", PRESET_NAMES[i], PRESET_NOZZLE[i]);
        (void)soft_label(btn, text, M3E_ROLE_ON_SURFACE, 10);
        lv_obj_set_user_data(btn, (void *)(uintptr_t)i);
        lv_obj_set_ext_click_area(btn, 8);
        lv_obj_add_event_cb(btn, preset_clicked, LV_EVENT_CLICKED, st);
        st->presets[i] = btn;
    }

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_t *apply = soft_box(footer, LV_PCT(100), 34, M3E_ROLE_SURFACE_CONTAINER_HIGH,
                               M3E_ROLE_OUTLINE_VARIANT);
    lv_obj_set_width(apply, LV_PCT(100));
    st->apply_label = m3e_label_create(apply, "Apply", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_ext_click_area(apply, 5);
    lv_obj_add_event_cb(apply, temp_apply, LV_EVENT_CLICKED, st);
    temp_paint(st);
}
