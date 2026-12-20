/*
 * Purpose: split temperature dialog with readout, hold steppers, presets and numeric keypad.
 * Ownership: dialog owns keypad widgets; callback state freed with the dialog.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: one state block per dialog, freed on LV_EVENT_DELETE.
 * Related: m3e_modal.c, m3e_button, m3e_tokens.
 */
#include "m3e/m3e_modal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

static const int STEPS[3] = {1, 5, 10};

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

static void update_display(temp_state_t *st) {
    st->value = (float)atof(st->buf);
    if (!isfinite(st->value))
        st->value = 0.0f;
    if (st->value < 0.0f)
        st->value = 0.0f;
    if (st->value > 300.0f) {
        st->value = 300.0f;
        strcpy(st->buf, "300");
    }
    char out[24];
    snprintf(out, sizeof(out), "%.0f °C", (double)st->value);
    lv_label_set_text(st->display, out);
    if (st->value != st->saved) {
        lv_label_set_text(st->state, "Unsaved target");
        snprintf(out, sizeof(out), "Apply %.0f°C", (double)st->value);
        m3e_button_set_label(st->apply, out);
    } else {
        lv_label_set_text(st->state, st->value > 0.0f ? "Target set" : "Heater off");
        m3e_button_set_label(st->apply, "Done");
    }
}

static void set_value(temp_state_t *st, float value) {
    if (!isfinite(value))
        value = 0;
    if (value < 0)
        value = 0;
    if (value > 300)
        value = 300;
    snprintf(st->buf, sizeof(st->buf), "%.3f", (double)value);
    size_t len = strlen(st->buf);
    while (len > 0 && st->buf[len - 1] == '0')
        st->buf[--len] = '\0';
    if (len > 0 && st->buf[len - 1] == '.')
        st->buf[--len] = '\0';
    update_display(st);
}

static void release_hold(temp_state_t *st) {
    if (st->hold) {
        lv_timer_delete(st->hold);
        st->hold = NULL;
    }
}

static void hold_tick(lv_timer_t *timer) {
    temp_state_t *st = lv_timer_get_user_data(timer);
    if (st)
        set_value(st, st->value + st->hold_delta);
}

static void stepper_pressed(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    int delta = (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    if (!st)
        return;
    release_hold(st);
    st->hold_delta = delta * st->step;
    set_value(st, st->value + st->hold_delta);
    st->hold = lv_timer_create(hold_tick, 85, st);
}

static void stepper_released(lv_event_t *e) {
    release_hold(lv_event_get_user_data(e));
}

static void key_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    if (!st || !lbl)
        return;
    const char *txt = lv_label_get_text(lbl);
    size_t len = strlen(st->buf);
    if (txt[0] == '<') {
        if (len > 0)
            st->buf[len - 1] = '\0';
        if (st->buf[0] == '\0')
            strcpy(st->buf, "0");
    } else if (txt[0] == '.') {
        if (!strchr(st->buf, '.') && len < sizeof(st->buf) - 1)
            strcat(st->buf, ".");
    } else if (txt[0] >= '0' && txt[0] <= '9') {
        if (len < sizeof(st->buf) - 1) {
            if (len == 1 && st->buf[0] == '0')
                st->buf[0] = '\0';
            strncat(st->buf, txt, 1);
        }
    }
    update_display(st);
}

static void preset_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    if (!st)
        return;
    set_value(st, (int)(intptr_t)lv_obj_get_user_data(lv_event_get_target(e)));
}

static void step_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *pill = lv_event_get_target(e);
    if (!st)
        return;
    st->step = (int)(intptr_t)lv_obj_get_user_data(pill);
    lv_obj_t *row = lv_obj_get_parent(pill);
    for (uint32_t i = 0; i < lv_obj_get_child_count(row); i++) {
        lv_obj_t *child = lv_obj_get_child(row, (int32_t)i);
        m3e_style_apply_bg(child,
                           child == pill ? M3E_ROLE_SECONDARY_CONTAINER : M3E_ROLE_SURFACE_LOW);
    }
}

static void temp_apply_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *footer = lv_obj_get_parent(btn);
    lv_obj_t *dialog = lv_obj_get_parent(footer);
    if (!st || !dialog)
        return;
    /* Close first: the dialog frees st, and the callback may delete more objects. */
    float value = isfinite(st->value) ? st->value : 0.0f;
    m3e_temp_apply_cb_t cb = st->on_apply;
    void *user_data = st->user_data;
    m3e_modal_close(dialog);
    if (cb)
        cb(value, user_data);
}

static void temp_cancel_cb(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void temp_delete_cb(lv_event_t *e) {
    temp_state_t *st = lv_event_get_user_data(e);
    if (st) {
        release_hold(st);
        lv_free(st);
    }
}

static lv_obj_t *add_box(lv_obj_t *parent, m3e_role_t bg, m3e_shape_t shape) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, true);
    m3e_style_apply_bg(box, bg);
    m3e_style_apply_shape(box, shape);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return box;
}

static lv_obj_t *add_stepper(lv_obj_t *parent, temp_state_t *st, const char *text, int delta,
                             int32_t size) {
    lv_obj_t *btn = m3e_button_create(parent, text, M3E_BUTTON_TONAL);
    lv_obj_set_style_min_width(btn, 0, 0);
    lv_obj_set_style_pad_hor(btn, 0, 0);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_ext_click_area(btn, 8);
    lv_obj_set_user_data(btn, (void *)(intptr_t)delta);
    lv_obj_add_event_cb(btn, stepper_pressed, LV_EVENT_PRESSED, st);
    lv_obj_add_event_cb(btn, stepper_released, LV_EVENT_RELEASED, st);
    lv_obj_add_event_cb(btn, stepper_released, LV_EVENT_PRESS_LOST, st);
    return btn;
}

static void add_key(lv_obj_t *pad, const char *text, temp_state_t *st, bool compact) {
    lv_obj_t *btn = m3e_button_create(pad, text, M3E_BUTTON_TONAL);
    lv_obj_set_width(btn, LV_PCT(31));
    lv_obj_set_style_min_width(btn, 0, 0);
    lv_obj_set_style_min_height(btn, compact ? 32 : 40, 0);
    lv_obj_set_ext_click_area(btn, 8);
    lv_obj_add_event_cb(btn, key_cb, LV_EVENT_CLICKED, st);
}

lv_obj_t *m3e_temp_dialog_create(lv_obj_t *parent, const char *title, float initial,
                                 m3e_temp_apply_cb_t on_apply, void *user_data) {
    bool compact = m3e_tokens_compact();
    lv_obj_t *dialog = m3e_modal_create(parent, title ? title : "Temperature");
    if (!dialog)
        return NULL;
    temp_state_t *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return NULL;
    }
    memset(st, 0, sizeof(*st));
    st->on_apply = on_apply;
    st->user_data = user_data;
    st->step = 5;
    lv_obj_set_user_data(dialog, st);
    lv_obj_add_event_cb(dialog, temp_delete_cb, LV_EVENT_DELETE, st);

    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(body, m3e_space(2), 0);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *left = lv_obj_create(body);
    lv_obj_set_scrollable(left, false);
    lv_obj_set_width(left, LV_PCT(46));
    lv_obj_set_height(left, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(left, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(left, 0, 0);
    lv_obj_set_style_pad_all(left, 0, 0);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    st->display = m3e_label_create(left, "0 °C", M3E_TEXT_HEADLINE, M3E_ROLE_PRIMARY);
    lv_obj_set_width(st->display, LV_PCT(100));
    lv_obj_set_style_text_align(st->display, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(
        st->display, m3e_font_resolve(compact ? &lv_font_montserrat_24 : &lv_font_montserrat_28),
        0);
    st->state = m3e_label_create(left, "Heater off", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(st->state, LV_PCT(100));
    lv_obj_set_style_text_align(st->state, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *steppers = lv_obj_create(left);
    lv_obj_set_scrollable(steppers, false);
    lv_obj_set_size(steppers, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(steppers, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(steppers, 0, 0);
    lv_obj_set_style_pad_all(steppers, 0, 0);
    lv_obj_set_flex_flow(steppers, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(steppers, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    add_stepper(steppers, st, "-", -1, compact ? 32 : 38);
    add_stepper(steppers, st, "+", 1, compact ? 32 : 38);

    lv_obj_t *step_row = add_box(left, M3E_ROLE_SURFACE, M3E_SHAPE_FULL);
    lv_obj_set_size(step_row, LV_PCT(100), compact ? 24 : 26);
    lv_obj_set_style_pad_column(step_row, m3e_space(1), 0);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *pill = add_box(
            step_row, i == 1 ? M3E_ROLE_SECONDARY_CONTAINER : M3E_ROLE_SURFACE_LOW, M3E_SHAPE_FULL);
        lv_obj_set_flex_grow(pill, 1);
        lv_obj_set_height(pill, LV_PCT(100));
        lv_obj_set_user_data(pill, (void *)(intptr_t)STEPS[i]);
        lv_obj_set_ext_click_area(pill, 8);
        lv_obj_add_event_cb(pill, step_cb, LV_EVENT_CLICKED, st);
        char text[8];
        snprintf(text, sizeof(text), "%d°", STEPS[i]);
        lv_obj_t *label = m3e_label_create(pill, text, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
        lv_obj_center(label);
    }

    static const int PRESETS[] = {210, 240, 260};
    static const char *const PRESET_NAMES[] = {"PLA", "PETG", "ABS"};
    lv_obj_t *presets = lv_obj_create(left);
    lv_obj_set_scrollable(presets, false);
    lv_obj_set_size(presets, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(presets, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(presets, 0, 0);
    lv_obj_set_style_pad_all(presets, 0, 0);
    lv_obj_set_style_pad_column(presets, m3e_space(1), 0);
    lv_obj_set_flex_flow(presets, LV_FLEX_FLOW_ROW);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *chip = add_box(presets, M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_SHAPE_FULL);
        lv_obj_set_flex_grow(chip, 1);
        lv_obj_set_height(chip, compact ? 28 : 32);
        lv_obj_set_ext_click_area(chip, 8);
        lv_obj_set_user_data(chip, (void *)(intptr_t)PRESETS[i]);
        lv_obj_add_event_cb(chip, preset_cb, LV_EVENT_CLICKED, st);
        lv_obj_t *label =
            m3e_label_create(chip, PRESET_NAMES[i], M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
        lv_obj_center(label);
    }

    lv_obj_t *pad = lv_obj_create(body);
    lv_obj_set_scrollable(pad, false);
    lv_obj_set_width(pad, LV_PCT(51));
    lv_obj_set_height(pad, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(pad, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pad, 0, 0);
    lv_obj_set_style_pad_all(pad, 0, 0);
    lv_obj_set_style_pad_gap(pad, m3e_space(1), 0);
    lv_obj_set_flex_flow(pad, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(pad, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    const char *keys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", "<"};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        add_key(pad, keys[i], st, compact);

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    st->apply = m3e_button_create(footer, "Done", M3E_BUTTON_FILLED);
    lv_obj_set_flex_grow(st->apply, 1);
    lv_obj_add_event_cb(cancel, temp_cancel_cb, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(st->apply, temp_apply_cb, LV_EVENT_CLICKED, st);

    st->saved = isfinite(initial) ? initial : 0.0f;
    if (st->saved < 0.0f)
        st->saved = 0.0f;
    if (st->saved > 300.0f)
        st->saved = 300.0f;
    set_value(st, st->saved);
    st->saved = st->value;
    update_display(st);
    return dialog;
}

void m3e_temp_dialog_set_value(lv_obj_t *dialog, float value) {
    temp_state_t *st = dialog ? lv_obj_get_user_data(dialog) : NULL;
    if (!st)
        return;
    if (!isfinite(value))
        value = 0.0f;
    set_value(st, value);
    st->saved = st->value;
    update_display(st);
}

float m3e_temp_dialog_get_value(const lv_obj_t *dialog) {
    temp_state_t *st = dialog ? lv_obj_get_user_data((lv_obj_t *)dialog) : NULL;
    return st ? st->value : 0.0f;
}

void m3e_temp_dialog_close(lv_obj_t *dialog) {
    m3e_modal_close(dialog);
}
