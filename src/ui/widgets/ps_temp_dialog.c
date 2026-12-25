/*
 * Purpose: split temperature dialog with readout, hold steppers, presets, and integer keypad.
 * Ownership: returned dialog and its scrim belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only; state, timers, and callbacks are not reentrant.
 * Allocation/lifetime: one state block per dialog, freed on LV_EVENT_DELETE with its timer.
 * Related: ui/widgets/ps_temp_dialog.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_temp_dialog.h"

#include "ui/ps_ui_m3.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define PS_TEMP_MIN_C 0
#define PS_TEMP_MAX_C 300
#define PS_TEMP_HOLD_MS 85u
#define PS_TEMP_MAX_DIGITS 3u
#define PS_TEMP_BUF_CAP 8u

static const int32_t PS_TEMP_STEPS[3] = {1, 5, 10};
static const int32_t PS_TEMP_PRESETS[3] = {210, 240, 260};
static const char *const PS_TEMP_PRESET_NAMES[3] = {"PLA", "PETG", "ABS"};

typedef enum {
    PS_TEMP_BUTTON_TEXT = 0,
    PS_TEMP_BUTTON_TONAL,
    PS_TEMP_BUTTON_FILLED
} ps_temp_button_variant_t;

typedef struct ps_temp_state {
    float value;
    float saved;
    char buf[PS_TEMP_BUF_CAP];
    int32_t step;
    int32_t hold_delta;
    lv_obj_t *dialog;
    lv_obj_t *display;
    lv_obj_t *state;
    lv_obj_t *apply;
    lv_obj_t *step_pills[3];
    lv_timer_t *hold;
    ps_temp_apply_cb_t on_apply;
    void *user_data;
} ps_temp_state_t;

static int32_t ps_temp_round_clamp(float value) {
    if (!isfinite(value))
        value = 0.0f;
    if (value < (float)PS_TEMP_MIN_C)
        value = (float)PS_TEMP_MIN_C;
    if (value > (float)PS_TEMP_MAX_C)
        value = (float)PS_TEMP_MAX_C;
    long rounded = lroundf(value);
    if (rounded < PS_TEMP_MIN_C)
        rounded = PS_TEMP_MIN_C;
    if (rounded > PS_TEMP_MAX_C)
        rounded = PS_TEMP_MAX_C;
    return (int32_t)rounded;
}

static void ps_temp_set_buf(ps_temp_state_t *st, int32_t value) {
    if (!st)
        return;
    snprintf(st->buf, sizeof(st->buf), "%d", (int)value);
}

static int32_t ps_temp_parse_buf(const char *buf) {
    if (!buf)
        return 0;
    int32_t value = 0;
    for (size_t i = 0; i < PS_TEMP_MAX_DIGITS && buf[i]; i++) {
        char c = buf[i];
        if (c < '0' || c > '9')
            continue;
        value = value * 10 + (c - '0');
    }
    return value;
}

static void ps_temp_set_button_label(lv_obj_t *button, const char *label) {
    if (!button)
        return;
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text)
        lv_label_set_text(text, label ? label : "");
}

static lv_obj_t *ps_temp_label_create(lv_obj_t *parent, const char *text, const lv_font_t *font,
                                      ps_ui_m3_color_role_t role_color) {
    if (!parent)
        return NULL;
    lv_obj_t *label = lv_label_create(parent);
    if (!label)
        return NULL;
    lv_label_set_text(label, text ? text : "");
    ps_ui_m3_apply_fg(label, role_color);
    if (font)
        ps_ui_m3_ptr(label, LV_STYLE_TEXT_FONT, font, 0);
    return label;
}

static lv_obj_t *ps_temp_label_px(lv_obj_t *parent, const char *text, int32_t px, uint16_t weight,
                                  ps_ui_m3_color_role_t role_color) {
    return ps_temp_label_create(parent, text, ps_ui_m3_font_px(px, weight), role_color);
}

static bool ps_temp_add_cb(lv_obj_t *obj, lv_event_cb_t cb, lv_event_code_t code, void *user_data) {
    return obj && lv_obj_add_event_cb(obj, cb, code, user_data) != NULL;
}

static void ps_temp_release_hold(ps_temp_state_t *st) {
    if (!st || !st->hold)
        return;
    lv_timer_t *hold = st->hold;
    st->hold = NULL;
    lv_timer_delete(hold);
}

static void ps_temp_update_display(ps_temp_state_t *st) {
    if (!st)
        return;
    int32_t parsed = ps_temp_parse_buf(st->buf);
    if (parsed < PS_TEMP_MIN_C)
        parsed = PS_TEMP_MIN_C;
    if (parsed > PS_TEMP_MAX_C) {
        parsed = PS_TEMP_MAX_C;
        ps_temp_set_buf(st, parsed);
    }
    st->value = (float)parsed;
    char out[32];
    if (st->display) {
        snprintf(out, sizeof(out), "%d °C", (int)parsed);
        lv_label_set_text(st->display, out);
    }
    if (st->value != st->saved) {
        if (st->state)
            lv_label_set_text(st->state, "Unsaved target");
        if (st->apply) {
            snprintf(out, sizeof(out), "Apply %d °C", (int)parsed);
            ps_temp_set_button_label(st->apply, out);
        }
    } else {
        if (st->state)
            lv_label_set_text(st->state, st->value > 0.0f ? "Target set" : "Heater off");
        ps_temp_set_button_label(st->apply, "Done");
    }
}

static void ps_temp_set_value_raw(ps_temp_state_t *st, float value) {
    if (!st)
        return;
    int32_t deg = ps_temp_round_clamp(value);
    st->value = (float)deg;
    ps_temp_set_buf(st, deg);
    ps_temp_update_display(st);
}

static void ps_temp_select_step(ps_temp_state_t *st, int index) {
    if (!st || index < 0 || index >= 3)
        return;
    st->step = PS_TEMP_STEPS[index];
    for (int i = 0; i < 3; i++) {
        lv_obj_t *pill = st->step_pills[i];
        if (!pill)
            continue;
        bool selected = i == index;
        lv_obj_set_state(pill, LV_STATE_CHECKED, selected);
        lv_obj_t *label = lv_obj_get_child(pill, 0);
        if (label)
            lv_obj_set_state(label, LV_STATE_CHECKED, selected);
        if (selected) {
            ps_ui_m3_apply_bg(pill, PS_UI_M3_ROLE_PRIMARY);
            ps_ui_m3_num(pill, LV_STYLE_RADIUS, ps_ui_m3_scale_px(20), 0);
            if (label)
                ps_ui_m3_apply_fg(label, PS_UI_M3_ROLE_ON_PRIMARY);
        } else {
            ps_ui_m3_apply_bg(pill, PS_UI_M3_ROLE_SECONDARY_CONTAINER);
            ps_ui_m3_num(pill, LV_STYLE_RADIUS, ps_ui_m3_scale_px(8), 0);
            if (label)
                ps_ui_m3_apply_fg(label, PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
        }
    }
}

static void ps_temp_dialog_deleted(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    ps_temp_state_t *st = lv_event_get_user_data(e);
    if (obj)
        lv_obj_set_user_data(obj, NULL);
    if (!st)
        return;
    ps_temp_release_hold(st);
    lv_free(st);
}

static void ps_temp_close_clicked(lv_event_t *e) {
    ps_temp_dialog_close(lv_event_get_user_data(e));
}

static void ps_temp_apply_clicked(lv_event_t *e) {
    ps_temp_state_t *st = lv_event_get_user_data(e);
    if (!st)
        return;
    /* Dismiss first: the dialog frees st, and the callback may delete more objects. */
    float value = isfinite(st->value) ? st->value : 0.0f;
    ps_temp_apply_cb_t cb = st->on_apply;
    void *user_data = st->user_data;
    lv_obj_t *dialog = st->dialog;
    ps_temp_dialog_close(dialog);
    if (cb)
        cb(value, user_data);
}

static void ps_temp_hold_tick(lv_timer_t *timer) {
    ps_temp_state_t *st = timer ? lv_timer_get_user_data(timer) : NULL;
    if (st)
        ps_temp_set_value_raw(st, st->value + (float)st->hold_delta);
}

static void ps_temp_stepper_pressed(lv_event_t *e) {
    ps_temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    if (!st || !btn)
        return;
    int delta = (int)(intptr_t)lv_obj_get_user_data(btn);
    ps_temp_release_hold(st);
    st->hold_delta = delta * st->step;
    ps_temp_set_value_raw(st, st->value + (float)st->hold_delta);
    st->hold = lv_timer_create(ps_temp_hold_tick, PS_TEMP_HOLD_MS, st);
}

static void ps_temp_stepper_released(lv_event_t *e) {
    ps_temp_release_hold(lv_event_get_user_data(e));
}

static void ps_temp_preset_clicked(lv_event_t *e) {
    ps_temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *chip = lv_event_get_target(e);
    if (!st || !chip)
        return;
    int preset = (int)(intptr_t)lv_obj_get_user_data(chip);
    ps_temp_set_value_raw(st, (float)preset);
}

static void ps_temp_step_clicked(lv_event_t *e) {
    ps_temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *pill = lv_event_get_target(e);
    if (!st || !pill)
        return;
    int step = (int)(intptr_t)lv_obj_get_user_data(pill);
    for (int i = 0; i < 3; i++) {
        if (PS_TEMP_STEPS[i] == step) {
            ps_temp_select_step(st, i);
            return;
        }
    }
}

static void ps_temp_key_clicked(lv_event_t *e) {
    ps_temp_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target(e);
    if (!st || !btn)
        return;
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    if (!lbl)
        return;
    const char *txt = lv_label_get_text(lbl);
    if (!txt || !txt[0])
        return;
    if (txt[0] == '<') {
        size_t len = strlen(st->buf);
        if (len > 0)
            st->buf[len - 1] = '\0';
        if (st->buf[0] == '\0') {
            st->buf[0] = '0';
            st->buf[1] = '\0';
        }
    } else if (txt[0] == '.') {
        return;
    } else if (txt[0] >= '0' && txt[0] <= '9') {
        size_t len = strlen(st->buf);
        if (len == 1 && st->buf[0] == '0')
            len = 0;
        if (len >= PS_TEMP_MAX_DIGITS)
            return;
        st->buf[len] = txt[0];
        st->buf[len + 1] = '\0';
    } else {
        return;
    }
    ps_temp_update_display(st);
}

static lv_obj_t *ps_temp_button_create(lv_obj_t *parent, const char *label,
                                       ps_temp_button_variant_t variant, bool compact) {
    if (!parent)
        return NULL;
    ps_ui_m3_color_role_t bg_role = PS_UI_M3_ROLE_SURFACE;
    ps_ui_m3_color_role_t fg_role = PS_UI_M3_ROLE_PRIMARY;
    bool solid = false;
    bool emphasis = false;
    switch (variant) {
    case PS_TEMP_BUTTON_TONAL:
        bg_role = PS_UI_M3_ROLE_SECONDARY_CONTAINER;
        fg_role = PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER;
        solid = true;
        break;
    case PS_TEMP_BUTTON_FILLED:
        bg_role = PS_UI_M3_ROLE_PRIMARY;
        fg_role = PS_UI_M3_ROLE_ON_PRIMARY;
        solid = true;
        emphasis = true;
        break;
    case PS_TEMP_BUTTON_TEXT:
    default:
        break;
    }
    int32_t min_h = compact ? 32 : 44;
    int32_t min_w = compact ? 40 : 64;
    int32_t pad_h = ps_ui_m3_scale_px(compact ? 8 : 16);
    int32_t pad_v = ps_ui_m3_scale_px(compact ? 4 : 8);
    lv_obj_t *btn = lv_button_create(parent);
    if (!btn)
        return NULL;
    lv_obj_set_scrollable(btn, false);
    ps_ui_m3_num(btn, LV_STYLE_MIN_HEIGHT, min_h, 0);
    ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, min_w, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_LEFT, pad_h, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_RIGHT, pad_h, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_TOP, pad_v, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_BOTTOM, pad_v, 0);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_RADIUS, ps_ui_m3_scale_px(12), 0);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(btn, 8);
    if (solid) {
        ps_ui_m3_apply_bg(btn, bg_role);
        ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
        ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_80, LV_STATE_PRESSED);
    } else {
        ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    }
    int32_t label_px = compact ? 10 : (emphasis ? 16 : 14);
    lv_obj_t *text = ps_temp_label_px(btn, label, label_px, 500, fg_role);
    if (!text) {
        lv_obj_delete(btn);
        return NULL;
    }
    lv_obj_center(text);
    return btn;
}

static lv_obj_t *ps_temp_container_create(lv_obj_t *parent, lv_flex_flow_t flow) {
    if (!parent)
        return NULL;
    lv_obj_t *box = lv_obj_create(parent);
    if (!box)
        return NULL;
    lv_obj_set_scrollable(box, false);
    ps_ui_m3_num(box, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(box, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(box, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(box, LV_STYLE_PAD_RIGHT, 0, 0);
    ps_ui_m3_num(box, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(box, LV_STYLE_PAD_BOTTOM, 0, 0);
    lv_obj_set_flex_flow(box, flow);
    return box;
}

static lv_obj_t *ps_temp_step_pill_create(lv_obj_t *parent, const char *text) {
    if (!parent)
        return NULL;
    lv_obj_t *pill = lv_button_create(parent);
    if (!pill)
        return NULL;
    lv_obj_remove_style_all(pill);
    lv_obj_set_scrollable(pill, false);
    ps_ui_m3_num(pill, LV_STYLE_PAD_LEFT, ps_ui_m3_scale_px(8), 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_RIGHT, ps_ui_m3_scale_px(8), 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_PAD_BOTTOM, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(pill, LV_STYLE_OUTLINE_WIDTH, ps_ui_m3_scale_px(1), LV_STATE_FOCUS_KEY);
    ps_ui_m3_color(pill, LV_STYLE_OUTLINE_COLOR, ps_ui_m3_role_color(PS_UI_M3_ROLE_OUTLINE),
                   LV_STATE_FOCUS_KEY);
    lv_obj_t *label = ps_temp_label_px(pill, text, 12, 500, PS_UI_M3_ROLE_ON_SURFACE);
    if (!label) {
        lv_obj_delete(pill);
        return NULL;
    }
    ps_ui_m3_num(label, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
    return pill;
}

static bool ps_temp_build_head(lv_obj_t *dialog, const char *title, bool compact) {
    lv_obj_t *head = ps_temp_container_create(dialog, LV_FLEX_FLOW_ROW);
    if (!head)
        return false;
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_height(head, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(head, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    lv_obj_t *title_label = ps_temp_label_px(head, title ? title : "Temperature", compact ? 12 : 20,
                                             500, PS_UI_M3_ROLE_ON_SURFACE);
    if (!title_label)
        return false;
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_flex_grow(title_label, 1);

    lv_obj_t *close = ps_temp_button_create(head, "X", PS_TEMP_BUTTON_TEXT, compact);
    if (!close)
        return false;
    int32_t close_size = ps_ui_m3_scale_px(32);
    if (close_size < 32)
        close_size = 32;
    lv_obj_set_size(close, close_size, close_size);
    ps_ui_m3_num(close, LV_STYLE_MIN_WIDTH, 0, 0);
    ps_ui_m3_num(close, LV_STYLE_MIN_HEIGHT, 0, 0);
    ps_ui_m3_num(close, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(close, LV_STYLE_PAD_RIGHT, 0, 0);
    ps_ui_m3_num(close, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(close, LV_STYLE_PAD_BOTTOM, 0, 0);
    ps_ui_m3_num(close, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
    ps_ui_m3_apply_bg(close, PS_UI_M3_ROLE_SECONDARY_CONTAINER);
    ps_ui_m3_num(close, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(close, LV_STYLE_BORDER_WIDTH, 0, 0);
    lv_obj_set_ext_click_area(close, 8);
    lv_obj_t *close_label = lv_obj_get_child(close, 0);
    if (close_label) {
        ps_ui_m3_apply_fg(close_label, PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
        const lv_font_t *font = ps_ui_m3_font_px(16, 400);
        if (font)
            ps_ui_m3_ptr(close_label, LV_STYLE_TEXT_FONT, font, 0);
    }
    return ps_temp_add_cb(close, ps_temp_close_clicked, LV_EVENT_CLICKED, dialog);
}

static bool ps_temp_add_stepper(lv_obj_t *parent, ps_temp_state_t *st, const char *text, int delta,
                                int32_t size, bool compact) {
    lv_obj_t *btn = ps_temp_button_create(parent, text, PS_TEMP_BUTTON_TONAL, compact);
    if (!btn)
        return false;
    ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_MIN_HEIGHT, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_RIGHT, 0, 0);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_ext_click_area(btn, 8);
    lv_obj_set_user_data(btn, (void *)(intptr_t)delta);
    if (!ps_temp_add_cb(btn, ps_temp_stepper_pressed, LV_EVENT_PRESSED, st))
        return false;
    if (!ps_temp_add_cb(btn, ps_temp_stepper_released, LV_EVENT_RELEASED, st))
        return false;
    if (!ps_temp_add_cb(btn, ps_temp_stepper_released, LV_EVENT_PRESS_LOST, st))
        return false;
    return true;
}

static bool ps_temp_build_steppers(lv_obj_t *left, ps_temp_state_t *st, bool compact) {
    lv_obj_t *row = ps_temp_container_create(left, LV_FLEX_FLOW_ROW);
    if (!row)
        return false;
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    int32_t size = compact ? 32 : 38;
    if (!ps_temp_add_stepper(row, st, "-", -1, size, compact))
        return false;
    return ps_temp_add_stepper(row, st, "+", 1, size, compact);
}

static bool ps_temp_build_steps(lv_obj_t *left, ps_temp_state_t *st, bool compact) {
    lv_obj_t *row = ps_temp_container_create(left, LV_FLEX_FLOW_ROW);
    if (!row)
        return false;
    lv_obj_set_size(row, LV_PCT(100), compact ? 32 : 36);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(row, LV_STYLE_PAD_COLUMN, ps_ui_m3_scale_px(3), 0);
    for (int i = 0; i < 3; i++) {
        char text[8];
        snprintf(text, sizeof(text), "%d °", (int)PS_TEMP_STEPS[i]);
        lv_obj_t *pill = ps_temp_step_pill_create(row, text);
        if (!pill)
            return false;
        lv_obj_set_flex_grow(pill, 1);
        lv_obj_set_width(pill, 0);
        lv_obj_set_height(pill, LV_PCT(100));
        lv_obj_set_ext_click_area(pill, 8);
        lv_obj_set_user_data(pill, (void *)(intptr_t)PS_TEMP_STEPS[i]);
        st->step_pills[i] = pill;
        if (!ps_temp_add_cb(pill, ps_temp_step_clicked, LV_EVENT_CLICKED, st))
            return false;
    }
    ps_temp_select_step(st, 1);
    return true;
}

static bool ps_temp_build_presets(lv_obj_t *left, ps_temp_state_t *st, bool compact) {
    lv_obj_t *row = ps_temp_container_create(left, LV_FLEX_FLOW_ROW);
    if (!row)
        return false;
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(row, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(1), 0);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *chip = lv_obj_create(row);
        if (!chip)
            return false;
        lv_obj_set_scrollable(chip, false);
        lv_obj_set_clickable(chip, true);
        ps_ui_m3_apply_bg(chip, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
        ps_ui_m3_apply_shape(chip, PS_UI_M3_SHAPE_FULL);
        ps_ui_m3_num(chip, LV_STYLE_BORDER_WIDTH, 0, 0);
        ps_ui_m3_num(chip, LV_STYLE_PAD_LEFT, 0, 0);
        ps_ui_m3_num(chip, LV_STYLE_PAD_RIGHT, 0, 0);
        ps_ui_m3_num(chip, LV_STYLE_PAD_TOP, 0, 0);
        ps_ui_m3_num(chip, LV_STYLE_PAD_BOTTOM, 0, 0);
        lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_flex_grow(chip, 1);
        lv_obj_set_height(chip, compact ? 32 : 36);
        lv_obj_set_ext_click_area(chip, 8);
        lv_obj_set_user_data(chip, (void *)(intptr_t)PS_TEMP_PRESETS[i]);
        lv_obj_t *label =
            ps_temp_label_px(chip, PS_TEMP_PRESET_NAMES[i], 10, 400, PS_UI_M3_ROLE_ON_SURFACE);
        if (!label)
            return false;
        lv_obj_center(label);
        if (!ps_temp_add_cb(chip, ps_temp_preset_clicked, LV_EVENT_CLICKED, st))
            return false;
    }
    return true;
}

static bool ps_temp_build_left(lv_obj_t *body, ps_temp_state_t *st, bool compact) {
    lv_obj_t *left = ps_temp_container_create(body, LV_FLEX_FLOW_COLUMN);
    if (!left)
        return false;
    lv_obj_set_width(left, LV_PCT(46));
    lv_obj_set_height(left, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    st->display = ps_temp_label_px(left, "0 °C", compact ? 24 : 28, 400, PS_UI_M3_ROLE_PRIMARY);
    if (!st->display)
        return false;
    lv_obj_set_width(st->display, LV_PCT(100));
    ps_ui_m3_num(st->display, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    st->state = ps_temp_label_px(left, "Heater off", 12, 400, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    if (!st->state)
        return false;
    lv_obj_set_width(st->state, LV_PCT(100));
    ps_ui_m3_num(st->state, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    if (!ps_temp_build_steppers(left, st, compact))
        return false;
    if (!ps_temp_build_steps(left, st, compact))
        return false;
    return ps_temp_build_presets(left, st, compact);
}

static bool ps_temp_build_keypad(lv_obj_t *body, ps_temp_state_t *st, bool compact) {
    lv_obj_t *pad = ps_temp_container_create(body, LV_FLEX_FLOW_ROW_WRAP);
    if (!pad)
        return false;
    lv_obj_set_width(pad, LV_PCT(51));
    lv_obj_set_height(pad, LV_SIZE_CONTENT);
    int32_t gap = ps_ui_m3_space(1);
    ps_ui_m3_num(pad, LV_STYLE_PAD_ROW, gap, 0);
    ps_ui_m3_num(pad, LV_STYLE_PAD_COLUMN, gap, 0);
    lv_obj_set_flex_align(pad, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    static const char *const keys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "<"};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        lv_obj_t *btn = ps_temp_button_create(pad, keys[i], PS_TEMP_BUTTON_TONAL, compact);
        if (!btn)
            return false;
        lv_obj_set_width(btn, LV_PCT(31));
        ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, 0, 0);
        ps_ui_m3_num(btn, LV_STYLE_MIN_HEIGHT, compact ? 32 : 40, 0);
        lv_obj_set_ext_click_area(btn, 8);
        if (!ps_temp_add_cb(btn, ps_temp_key_clicked, LV_EVENT_CLICKED, st))
            return false;
    }
    return true;
}

static bool ps_temp_build_body(lv_obj_t *dialog, ps_temp_state_t *st, bool compact) {
    lv_obj_t *body = ps_temp_container_create(dialog, LV_FLEX_FLOW_ROW);
    if (!body)
        return false;
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_height(body, LV_SIZE_CONTENT);
    ps_ui_m3_num(body, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    if (!ps_temp_build_left(body, st, compact))
        return false;
    return ps_temp_build_keypad(body, st, compact);
}

static bool ps_temp_build_footer(lv_obj_t *dialog, ps_temp_state_t *st, bool compact) {
    lv_obj_t *footer = ps_temp_container_create(dialog, LV_FLEX_FLOW_ROW);
    if (!footer)
        return false;
    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_set_height(footer, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(footer, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    lv_obj_t *cancel = ps_temp_button_create(footer, "Cancel", PS_TEMP_BUTTON_TEXT, compact);
    if (!cancel)
        return false;
    st->apply = ps_temp_button_create(footer, "Done", PS_TEMP_BUTTON_FILLED, compact);
    if (!st->apply)
        return false;
    lv_obj_set_flex_grow(st->apply, 1);
    if (!ps_temp_add_cb(cancel, ps_temp_close_clicked, LV_EVENT_CLICKED, dialog))
        return false;
    return ps_temp_add_cb(st->apply, ps_temp_apply_clicked, LV_EVENT_CLICKED, st);
}

lv_obj_t *ps_temp_dialog_create(lv_obj_t *parent, const char *title, float initial,
                                ps_temp_apply_cb_t on_apply, void *user_data) {
    if (!parent)
        return NULL;
    bool compact = ps_ui_m3_compact();
    lv_obj_t *scrim = lv_obj_create(parent);
    if (!scrim)
        return NULL;
    lv_obj_set_scrollable(scrim, false);
    lv_obj_set_ignore_layout(scrim, true);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(scrim, 0, 0);
    ps_ui_m3_apply_bg(scrim, PS_UI_M3_ROLE_SCRIM);
    ps_ui_m3_num(scrim, LV_STYLE_BG_OPA, LV_OPA_60, 0);
    ps_ui_m3_num(scrim, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(scrim, LV_STYLE_RADIUS, 0, 0);
    ps_ui_m3_num(scrim, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(scrim, LV_STYLE_PAD_RIGHT, 0, 0);
    ps_ui_m3_num(scrim, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(scrim, LV_STYLE_PAD_BOTTOM, 0, 0);

    lv_obj_t *dialog = lv_obj_create(scrim);
    if (!dialog) {
        lv_obj_delete(scrim);
        return NULL;
    }
    lv_obj_set_scrollable(dialog, false);
    lv_obj_set_width(dialog, LV_PCT(82));
    lv_obj_set_height(dialog, LV_SIZE_CONTENT);
    ps_ui_m3_num(dialog, LV_STYLE_MAX_WIDTH, 440, 0);
    lv_obj_center(dialog);
    ps_ui_m3_apply_bg(dialog, PS_UI_M3_ROLE_SURFACE_CONTAINER);
    ps_ui_m3_apply_shape(dialog, PS_UI_M3_SHAPE_XXL);
    int32_t pad = compact ? ps_ui_m3_space(3) : ps_ui_m3_space(6);
    ps_ui_m3_num(dialog, LV_STYLE_RADIUS, compact ? 18 : 22, 0);
    ps_ui_m3_num(dialog, LV_STYLE_PAD_LEFT, pad, 0);
    ps_ui_m3_num(dialog, LV_STYLE_PAD_RIGHT, pad, 0);
    ps_ui_m3_num(dialog, LV_STYLE_PAD_TOP, pad, 0);
    ps_ui_m3_num(dialog, LV_STYLE_PAD_BOTTOM, pad, 0);
    ps_ui_m3_num(dialog, LV_STYLE_PAD_ROW, compact ? ps_ui_m3_space(2) : ps_ui_m3_space(4), 0);
    ps_ui_m3_num(dialog, LV_STYLE_SHADOW_WIDTH, 8, 0);
    ps_ui_m3_num(dialog, LV_STYLE_SHADOW_OPA, LV_OPA_20, 0);
    ps_ui_m3_color(dialog, LV_STYLE_SHADOW_COLOR, ps_ui_m3_role_color(PS_UI_M3_ROLE_SHADOW), 0);
    lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);

    ps_temp_state_t *st = lv_malloc_zeroed(sizeof(*st));
    if (!st) {
        lv_obj_delete(scrim);
        return NULL;
    }
    st->on_apply = on_apply;
    st->user_data = user_data;
    st->step = 5;
    st->dialog = dialog;
    lv_obj_set_user_data(dialog, st);
    if (!ps_temp_add_cb(dialog, ps_temp_dialog_deleted, LV_EVENT_DELETE, st)) {
        lv_obj_set_user_data(dialog, NULL);
        lv_free(st);
        lv_obj_delete(scrim);
        return NULL;
    }

    if (!ps_temp_build_head(dialog, title, compact) || !ps_temp_build_body(dialog, st, compact) ||
        !ps_temp_build_footer(dialog, st, compact)) {
        lv_obj_delete(scrim);
        return NULL;
    }

    int32_t initial_deg = ps_temp_round_clamp(initial);
    st->saved = (float)initial_deg;
    st->value = (float)initial_deg;
    ps_temp_set_buf(st, initial_deg);
    ps_temp_update_display(st);
    return dialog;
}

void ps_temp_dialog_set_value(lv_obj_t *dialog, float value) {
    ps_temp_state_t *st = dialog ? lv_obj_get_user_data(dialog) : NULL;
    if (!st)
        return;
    int32_t deg = ps_temp_round_clamp(value);
    st->saved = (float)deg;
    st->value = (float)deg;
    ps_temp_set_buf(st, deg);
    ps_temp_update_display(st);
}

float ps_temp_dialog_get_value(lv_obj_t *dialog) {
    ps_temp_state_t *st = dialog ? lv_obj_get_user_data(dialog) : NULL;
    return st ? st->value : 0.0f;
}

void ps_temp_dialog_close(lv_obj_t *dialog) {
    if (!dialog)
        return;
    lv_obj_t *scrim = lv_obj_get_parent(dialog);
    if (scrim)
        lv_obj_delete(scrim);
}
