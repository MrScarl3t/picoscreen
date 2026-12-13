/*
 * Purpose: heater temperature dialog: heater pills, rotary dial, step pills, presets, apply.
 * Ownership: Creates widgets under the caller's layer; state freed with the modal.
 * Threading: Single UI thread only.
 * Lifetime: LVGL-owned; one calloc-free state block freed on dialog delete.
 * Related: ps_modals.c, libs/m3e/src/m3e_viz_dial.c, libs/m3e/m3e_modal.h
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static const char *const PRESET_NAMES[] = {"Off", "PLA", "TPU", "PETG", "ABS", "ASA"};
static const int PRESET_VALUES[3][6] = {
    {0, 205, 220, 240, 250, 255}, {0, 60, 50, 80, 100, 100}, {0, 40, 40, 40, 45, 45}};

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *dial;
    lv_obj_t *chip;
    lv_obj_t *apply;
    lv_obj_t *pills[3];
    lv_obj_t *preset_labels[6];
    const ps_ui_model *model;
    lv_timer_t *tick;
    int active;
    int target[3];
} temp_state;

static int temp_max(int heater) {
    return heater == 1
               ? (int)PS_INTENT_MAX_BED_C
               : (heater == 2 ? (int)PS_INTENT_MAX_CHAMBER_C : (int)PS_INTENT_MAX_TOOLHEAD_C);
}

static int preset_value(const temp_state *st, int preset) {
    return preset > 0 ? PRESET_VALUES[st->active][preset] : 0;
}

static lv_obj_t *s_open;

static void free_on_delete(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (st) {
        if (st->tick)
            lv_timer_delete(st->tick);
        lv_free(st);
    }
    s_open = NULL;
}

static void paint_chip(temp_state *st) {
    char text[48];
    int now = st->active == 0   ? (int)st->model->snap.hotend.current_c
              : st->active == 1 ? (int)st->model->snap.bed.current_c
                                : (int)st->model->snap.chamber.current_c;
    snprintf(text, sizeof(text), "Now %d°C - Max %d°", now, temp_max(st->active));
    lv_label_set_text(st->chip, text);
}

static void chip_tick(lv_timer_t *timer) {
    temp_state *st = timer ? lv_timer_get_user_data(timer) : NULL;
    if (st)
        paint_chip(st);
}

static void paint(temp_state *st) {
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
    paint_chip(st);
    snprintf(text, sizeof(text), "Apply %d °C", st->target[st->active]);
    m3e_button_set_label(st->apply, text);
    for (int i = 0; i < 6; i++) {
        if (!st->preset_labels[i])
            continue;
        snprintf(text, sizeof(text), "%s %d°", PRESET_NAMES[i], preset_value(st, i));
        lv_label_set_text(st->preset_labels[i], text);
    }
}

static void dial_changed(void *user, int32_t value) {
    temp_state *st = user;
    if (!st)
        return;
    st->target[st->active] = (int)value;
    paint(st);
}

static void select_pill(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    int heater = (int)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    if (!st || heater < 0 || heater > 2 || heater == st->active)
        return;
    st->active = heater;
    m3e_temp_dial_set_range(st->dial, 0, temp_max(heater));
    m3e_temp_dial_set_value(st->dial, st->target[heater]);
    st->target[heater] = m3e_temp_dial_get_value(st->dial);
    paint(st);
}

static void select_step(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    int delta = (int)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    if (!st)
        return;
    (void)m3e_temp_dial_step(st->dial, delta);
    st->target[st->active] = m3e_temp_dial_get_value(st->dial);
    paint(st);
}

static void select_preset(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    int preset = (int)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    if (!st)
        return;
    m3e_temp_dial_set_value(st->dial, preset_value(st, preset));
    st->target[st->active] = m3e_temp_dial_get_value(st->dial);
    paint(st);
}

static void close_dialog(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void apply_dialog(lv_event_t *e) {
    temp_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    int32_t value = m3e_temp_dial_get_value(st->dial);
    (void)ps_ui_intent_submit(ps_intent_heater((ps_heater_target)st->active, (float)value));
    ps_toast(ps_ui_layer(), "Heater target sent");
    m3e_modal_close(st->dialog);
}

static lv_obj_t *make_pill(lv_obj_t *parent, temp_state *st, int heater, const char *label,
                           m3e_role_t dot, int32_t height) {
    lv_obj_t *pill = ps_ui_flat_box(parent, height, M3E_ROLE_SURFACE_LOW, false);
    lv_obj_set_flex_grow(pill, 1);
    lv_obj_set_width(pill, 0);
    ps_ui_pad(pill, 0, 0, 3);
    ps_ui_dot(pill, dot, 6);
    lv_obj_t *text = m3e_label_create(pill, label, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(text, &lv_font_montserrat_10);
    lv_obj_set_user_data(pill, (void *)(uintptr_t)heater);
    lv_obj_set_ext_click_area(pill, 4);
    lv_obj_add_event_cb(pill, select_pill, LV_EVENT_CLICKED, st);
    st->pills[heater] = pill;
    return pill;
}

static void make_preset(lv_obj_t *parent, temp_state *st, int index, int32_t height) {
    lv_obj_t *btn = ps_ui_flat_box(parent, height, M3E_ROLE_SURFACE_CONTAINER_HIGH, true);
    lv_obj_set_width(btn, LV_PCT(31));
    lv_obj_t *label =
        m3e_label_create(btn, PRESET_NAMES[index], M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_10);
    lv_obj_set_user_data(btn, (void *)(uintptr_t)index);
    lv_obj_add_event_cb(btn, select_preset, LV_EVENT_CLICKED, st);
    st->preset_labels[index] = label;
}

void ps_modal_temp(lv_obj_t *parent, const ps_ui_ctx *ctx, const char *title,
                   ps_heater_target heater, int initial) {
    if (!ctx || !ctx->model || s_open)
        return;
    bool compact = m3e_tokens_compact();
    int32_t pad = compact ? 8 : 12;
    int32_t gap = compact ? 4 : 8;
    int32_t head_h = compact ? 22 : 28;
    int32_t pill_h = compact ? 18 : 22;
    int32_t step_h = compact ? 18 : 22;
    lv_obj_t *dialog = m3e_modal_create(parent, "");
    lv_obj_set_width(dialog, LV_PCT(96));
    ps_ui_pad(dialog, pad, gap, gap);
    m3e_style_apply_shape(dialog, M3E_SHAPE_LG);
    lv_obj_set_hidden(lv_obj_get_child(dialog, 0), true);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, gap, 0);

    temp_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->model = ctx->model;
    st->active = (int)heater;
    if (st->active == 1 && !(ctx->model->caps.flags & PS_CAP_HEATER_BED))
        st->active = 0;
    if (st->active == 2 && !(ctx->model->caps.flags & PS_CAP_CHAMBER))
        st->active = 0;
    st->target[0] = (int)ctx->model->snap.hotend.target_c;
    st->target[1] = (int)ctx->model->snap.bed.target_c;
    st->target[2] = (int)ctx->model->snap.chamber.target_c;
    st->target[st->active] = initial;
    lv_obj_add_event_cb(dialog, free_on_delete, LV_EVENT_DELETE, st);
    s_open = dialog;
    st->tick = lv_timer_create(chip_tick, 500, st);

    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_size(head, LV_PCT(100), head_h);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *name = m3e_label_create(head, title ? title : "Temperature", M3E_TEXT_CAPTION,
                                      M3E_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(name, 1);
    st->chip = ps_ui_chip(head, "", M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER);
    ps_ui_text_font(st->chip, &lv_font_montserrat_10);
    lv_obj_t *close = m3e_button_create(head, LV_SYMBOL_CLOSE, M3E_BUTTON_TEXT);
    ps_ui_compact_button(close, head_h);
    lv_obj_add_event_cb(close, close_dialog, LV_EVENT_CLICKED, dialog);

    lv_obj_t *pills = ps_ui_row(body);
    lv_obj_set_size(pills, LV_PCT(100), pill_h);
    ps_ui_pad(pills, 0, 0, gap);
    make_pill(pills, st, 0, "T0", M3E_ROLE_ERROR, pill_h);
    if (ctx->model->caps.flags & PS_CAP_HEATER_BED)
        make_pill(pills, st, 1, "Bed", M3E_ROLE_PRIMARY, pill_h);
    if (ctx->model->caps.flags & PS_CAP_CHAMBER)
        make_pill(pills, st, 2, "Chm", M3E_ROLE_TERTIARY, pill_h);

    lv_obj_t *main = ps_ui_row(body);
    lv_obj_set_size(main, LV_PCT(100), 120);
    ps_ui_pad(main, 0, 0, gap);
    lv_obj_t *left = ps_ui_col(main);
    lv_obj_set_size(left, LV_PCT(50), 120);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *dial_box = ps_ui_col(left);
    lv_obj_set_size(dial_box, 120, 120);
    lv_obj_set_flex_grow(dial_box, 0);
    st->dial = m3e_temp_dial_create(dial_box, 0, temp_max(st->active));
    m3e_temp_dial_set_size(st->dial, 120);
    m3e_temp_dial_set_changed_cb(st->dial, dial_changed, st);
    m3e_temp_dial_set_value(st->dial, st->target[st->active]);
    st->target[st->active] = m3e_temp_dial_get_value(st->dial);

    lv_obj_t *presets = lv_obj_create(main);
    lv_obj_set_scrollable(presets, false);
    lv_obj_set_flex_grow(presets, 1);
    lv_obj_set_width(presets, 0);
    lv_obj_set_height(presets, 120);
    lv_obj_set_flex_flow(presets, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(presets, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_transparent(presets);
    ps_ui_pad(presets, 0, gap, gap);
    for (int i = 0; i < 6; i++)
        make_preset(presets, st, i, compact ? 30 : 40);

    lv_obj_t *steps = ps_ui_row(body);
    lv_obj_set_size(steps, LV_PCT(100), step_h);
    ps_ui_pad(steps, 0, 0, gap);
    static const int STEP_VALUES[] = {1, 5, 10};
    for (int i = 0; i < 3; i++) {
        char text[8];
        snprintf(text, sizeof(text), "+%d°", STEP_VALUES[i]);
        lv_obj_t *btn = ps_ui_flat_box(steps, step_h, M3E_ROLE_SURFACE_LOW, false);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_width(btn, 0);
        lv_obj_t *label = m3e_label_create(btn, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
        ps_ui_text_font(label, &lv_font_montserrat_10);
        lv_obj_set_user_data(btn, (void *)(uintptr_t)STEP_VALUES[i]);
        lv_obj_set_ext_click_area(btn, 6);
        lv_obj_add_event_cb(btn, select_step, LV_EVENT_CLICKED, st);
    }

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_set_width(footer, LV_PCT(100));
    st->apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_set_width(st->apply, LV_PCT(100));
    lv_obj_add_event_cb(st->apply, apply_dialog, LV_EVENT_CLICKED, st);
    paint(st);
}
