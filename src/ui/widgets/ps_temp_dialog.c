/*
 * Purpose: split temperature dialog with readout, hold steppers, presets, and integer keypad.
 * Ownership: returned dialog and its scrim belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only; state, timers, and callbacks are not reentrant.
 * Allocation/lifetime: one state block per dialog, freed on LV_EVENT_DELETE with its timer.
 * Related: ui/widgets/ps_temp_dialog.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_temp_dialog.h"

#include "ui/widgets/ps_ui_button.h"
#include "ui/widgets/ps_ui_modal.h"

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
        snprintf(out, sizeof(out), "%d°C", (int)parsed);
        lv_label_set_text(st->display, out);
    }
    if (st->value != st->saved) {
        if (st->state)
            lv_label_set_text(st->state, "Unsaved target");
        if (st->apply) {
            snprintf(out, sizeof(out), "Apply %d°C", (int)parsed);
            ps_ui_m3_button_set_label(st->apply, out);
        }
    } else {
        if (st->state)
            lv_label_set_text(st->state, st->value > 0.0f ? "Target set" : "Heater off");
        ps_ui_m3_button_set_label(st->apply, "Done");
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
    st->step = (int)(intptr_t)lv_obj_get_user_data(pill);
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

static bool ps_temp_add_stepper(lv_obj_t *parent, ps_temp_state_t *st, m3_material_symbol_t symbol,
                                int delta, int32_t size) {
    lv_obj_t *btn = ps_ui_m3_icon_button_create(parent, symbol, PS_UI_M3_BUTTON_TONAL);
    if (!btn)
        return false;
    lv_obj_set_size(btn, size, size);
    lv_obj_set_ext_click_area(btn, (ps_ui_m3_scale_px(48) - size + 1) / 2);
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
    int32_t size = ps_ui_m3_scale_px(compact ? 40 : 48);
    return ps_temp_add_stepper(row, st, M3_MATERIAL_SYMBOL_REMOVE, -1, size) &&
           ps_temp_add_stepper(row, st, M3_MATERIAL_SYMBOL_ADD, 1, size);
}

static bool ps_temp_build_steps(lv_obj_t *left, ps_temp_state_t *st, bool compact) {
    lv_obj_t *row = ps_ui_m3_connected_group_create(left);
    if (!row)
        return false;
    lv_obj_set_size(row, LV_PCT(100), compact ? 32 : 36);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(row, LV_STYLE_PAD_COLUMN, ps_ui_m3_scale_px(3), 0);
    for (int i = 0; i < 3; i++) {
        char text[8];
        snprintf(text, sizeof(text), "%d°", (int)PS_TEMP_STEPS[i]);
        lv_obj_t *pill = ps_ui_m3_connected_group_add(row, text, i == 1, NULL, NULL);
        if (!pill)
            return false;
        lv_obj_set_flex_grow(pill, 1);
        lv_obj_set_width(pill, 0);
        lv_obj_set_height(pill, LV_PCT(100));
        lv_obj_set_ext_click_area(pill, 8);
        lv_obj_set_user_data(pill, (void *)(intptr_t)PS_TEMP_STEPS[i]);
        if (!ps_temp_add_cb(pill, ps_temp_step_clicked, LV_EVENT_CLICKED, st))
            return false;
    }
    return true;
}

static bool ps_temp_build_presets(lv_obj_t *left, ps_temp_state_t *st, bool compact) {
    lv_obj_t *row = ps_temp_container_create(left, LV_FLEX_FLOW_ROW);
    if (!row)
        return false;
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(row, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(1), 0);
    const lv_font_t *font = ps_ui_m3_font_base(LV_MAX(12, ps_ui_m3_scale_px(12)));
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
            ps_temp_label_create(chip, PS_TEMP_PRESET_NAMES[i], font, PS_UI_M3_ROLE_ON_SURFACE);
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
    ps_ui_m3_num(left, LV_STYLE_PAD_ROW, ps_ui_m3_space(1), 0);
    st->display = ps_temp_label_px(left, "0°C", compact ? 24 : 28, 400, PS_UI_M3_ROLE_PRIMARY);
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
        lv_obj_t *btn = ps_ui_m3_button_create(pad, keys[i], PS_UI_M3_BUTTON_TONAL);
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
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    ps_ui_m3_num(body, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    if (!ps_temp_build_left(body, st, compact))
        return false;
    return ps_temp_build_keypad(body, st, compact);
}

static bool ps_temp_build_footer(lv_obj_t *dialog, ps_temp_state_t *st) {
    lv_obj_t *footer = ps_ui_m3_modal_footer(dialog);
    lv_obj_t *cancel = ps_ui_m3_button_create(footer, "Cancel", PS_UI_M3_BUTTON_TEXT);
    if (!cancel)
        return false;
    st->apply = ps_ui_m3_button_create(footer, "Done", PS_UI_M3_BUTTON_FILLED);
    if (!st->apply)
        return false;
    lv_obj_set_flex_grow(st->apply, 1);
    if (!ps_temp_add_cb(cancel, ps_temp_close_clicked, LV_EVENT_CLICKED, dialog))
        return false;
    return ps_temp_add_cb(st->apply, ps_temp_apply_clicked, LV_EVENT_CLICKED, st);
}

lv_obj_t *ps_temp_dialog_create(lv_obj_t *parent, const char *title, float initial,
                                ps_temp_apply_cb_t on_apply, void *user_data) {
    bool compact = ps_ui_m3_compact();
    lv_obj_t *dialog =
        ps_ui_m3_modal_create_with_close_label(parent, title ? title : "Temperature", "X");
    if (!dialog)
        return NULL;

    ps_temp_state_t *st = lv_malloc_zeroed(sizeof(*st));
    if (!st) {
        ps_ui_m3_modal_close(dialog);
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
        ps_ui_m3_modal_close(dialog);
        return NULL;
    }

    if (!ps_temp_build_body(dialog, st, compact) || !ps_temp_build_footer(dialog, st)) {
        ps_ui_m3_modal_close(dialog);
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
    ps_ui_m3_modal_close(dialog);
}
