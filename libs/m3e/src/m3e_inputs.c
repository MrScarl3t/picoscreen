/*
 * Purpose: builds slider, stepper, chip bar and compact keyboard inputs.
 * Ownership: objects belong to the caller's LVGL tree; callbacks are caller-owned.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: stepper state and button contexts freed on LV_EVENT_DELETE.
 * Related: m3e_tokens.
 */
#include "m3e/m3e_inputs.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

typedef struct {
    int32_t min, max, value, step;
    lv_obj_t *label;
} stepper_state_t;

typedef struct {
    stepper_state_t *st;
    int32_t sign;
} step_ctx_t;

lv_obj_t *m3e_slider_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value) {
    lv_obj_t *slider = lv_slider_create(parent);
    lv_obj_set_width(slider, LV_PCT(100));
    lv_obj_set_height(slider, 24);
    lv_obj_set_ext_click_area(slider, 8);
    lv_obj_set_style_pad_all(slider, 0, 0);
    lv_obj_add_style(slider, m3e_bg_style(M3E_ROLE_SURFACE_CONTAINER_HIGH), LV_PART_MAIN);
    lv_obj_add_style(slider, m3e_bg_style(M3E_ROLE_PRIMARY), LV_PART_INDICATOR);
    lv_obj_add_style(slider, m3e_bg_style(M3E_ROLE_PRIMARY), LV_PART_KNOB);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 0, LV_PART_KNOB);
    lv_slider_set_range(slider, min, max);
    lv_slider_set_value(slider, value, LV_ANIM_OFF);
    return slider;
}

void m3e_slider_set_value(lv_obj_t *slider, int32_t value) {
    if (slider)
        lv_slider_set_value(slider, value, LV_ANIM_OFF);
}

int32_t m3e_slider_get_value(const lv_obj_t *slider) {
    return slider ? lv_slider_get_value((lv_obj_t *)slider) : 0;
}

static void stepper_refresh(stepper_state_t *st) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", (int)st->value);
    lv_label_set_text(st->label, buf);
}

static void step_delete(lv_event_t *e) {
    step_ctx_t *ctx = lv_event_get_user_data(e);
    if (ctx)
        lv_free(ctx);
}

static void step_click(lv_event_t *e) {
    step_ctx_t *ctx = lv_event_get_user_data(e);
    if (!ctx || !ctx->st)
        return;
    stepper_state_t *st = ctx->st;
    int64_t next = (int64_t)st->value + (int64_t)ctx->sign * (int64_t)st->step;
    if (next < st->min)
        next = st->min;
    if (next > st->max)
        next = st->max;
    st->value = (int32_t)next;
    stepper_refresh(st);
}

static step_ctx_t *add_step_button(lv_obj_t *row, stepper_state_t *st, const char *text,
                                   int32_t sign) {
    lv_obj_t *btn = m3e_button_create(row, text, M3E_BUTTON_TONAL);
    lv_obj_set_size(btn, 48, 48);
    lv_obj_set_style_min_width(btn, 48, 0);
    lv_obj_set_ext_click_area(btn, 8);
    step_ctx_t *ctx = lv_malloc(sizeof(*ctx));
    if (ctx) {
        ctx->st = st;
        ctx->sign = sign;
        lv_obj_set_user_data(btn, ctx);
        lv_obj_add_event_cb(btn, step_delete, LV_EVENT_DELETE, ctx);
        lv_obj_add_event_cb(btn, step_click, LV_EVENT_CLICKED, ctx);
    }
    return ctx;
}

static void stepper_delete(lv_event_t *e) {
    stepper_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

lv_obj_t *m3e_stepper_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_pad_column(row, m3e_space(2), 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    stepper_state_t *st = lv_malloc(sizeof(*st));
    if (!st) {
        lv_obj_delete(row);
        return NULL;
    }
    st->min = min;
    st->max = max;
    st->value = value < min ? min : (value > max ? max : value);
    st->step = 1;
    lv_obj_set_user_data(row, st);
    lv_obj_add_event_cb(row, stepper_delete, LV_EVENT_DELETE, st);

    add_step_button(row, st, "-", -1);
    st->label = m3e_label_create(row, "", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(st->label, 48);
    lv_obj_set_style_text_align(st->label, LV_TEXT_ALIGN_CENTER, 0);
    add_step_button(row, st, "+", 1);
    stepper_refresh(st);
    return row;
}

void m3e_stepper_set_value(lv_obj_t *stepper, int32_t value) {
    stepper_state_t *st = stepper ? lv_obj_get_user_data(stepper) : NULL;
    if (!st)
        return;
    if (value < st->min)
        value = st->min;
    if (value > st->max)
        value = st->max;
    st->value = value;
    stepper_refresh(st);
}

int32_t m3e_stepper_get_value(const lv_obj_t *stepper) {
    stepper_state_t *st = stepper ? lv_obj_get_user_data((lv_obj_t *)stepper) : NULL;
    return st ? st->value : 0;
}

void m3e_stepper_set_step(lv_obj_t *stepper, int32_t step) {
    stepper_state_t *st = stepper ? lv_obj_get_user_data(stepper) : NULL;
    if (st && step > 0)
        st->step = step;
}

lv_obj_t *m3e_chip_bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_set_scrollable(bar, false);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    /* One segmented shell: low surface, 1 px outline-variant hairline, 12 px
     * corners and a 3 px inset so the chips never look detached. */
    m3e_style_apply_bg(bar, M3E_ROLE_SURFACE_LOW);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(bar, m3e_color(M3E_ROLE_OUTLINE_VARIANT), 0);
    lv_obj_set_style_radius(bar, 12, 0);
    lv_obj_set_style_clip_corner(bar, true, 0);
    lv_obj_set_style_pad_all(bar, 3, 0);
    lv_obj_set_style_pad_column(bar, 2, 0);
    lv_obj_set_style_pad_row(bar, 2, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return bar;
}

static void chip_toggle_cb(lv_event_t *e) {
    lv_obj_t *chip = lv_event_get_target(e);
    lv_obj_t *text = lv_event_get_user_data(e);
    if (!text)
        return;
    if (lv_obj_has_state(chip, LV_STATE_CHECKED)) {
        lv_obj_add_state(text, LV_STATE_CHECKED);
    } else {
        lv_obj_remove_state(text, LV_STATE_CHECKED);
    }
}

lv_obj_t *m3e_chip_bar_add(lv_obj_t *bar, const char *label, bool selected, lv_event_cb_t cb,
                           void *user_data) {
    lv_obj_t *chip = lv_button_create(bar);
    lv_obj_set_scrollable(chip, false);
    lv_obj_set_checkable(chip, true);
    lv_obj_set_style_min_height(chip, 32, 0);
    lv_obj_set_ext_click_area(chip, 8);
    lv_obj_set_style_min_width(chip, 0, 0);
    lv_obj_set_style_pad_hor(chip, m3e_space(3), 0);
    lv_obj_set_style_pad_ver(chip, 2, 0);
    lv_obj_set_style_shadow_width(chip, 0, 0);
    int32_t radius = lv_obj_get_style_radius(bar, 0) - lv_obj_get_style_pad_top(bar, 0) -
                     lv_obj_get_style_border_width(bar, 0);
    lv_obj_set_style_radius(chip, LV_MAX(0, radius), 0);
    /* Unselected chips are flat: no fill, no border, no ring. The active chip
     * is the only filled pill in the shell. */
    lv_obj_set_style_bg_opa(chip, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chip, 0, 0);
    lv_obj_set_style_outline_width(chip, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(chip, 0, LV_STATE_FOCUS_KEY);
    lv_obj_add_style(chip, m3e_bg_style(M3E_ROLE_PRIMARY_CONTAINER), LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, LV_STATE_CHECKED);
    lv_obj_set_style_radius(chip, 9, LV_STATE_CHECKED);
    lv_obj_t *text =
        m3e_label_create(chip, label ? label : "", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_add_style(text, m3e_fg_style(M3E_ROLE_ON_PRIMARY_CONTAINER), LV_STATE_CHECKED);
    lv_obj_center(text);
    if (selected) {
        lv_obj_add_state(chip, LV_STATE_CHECKED);
        lv_obj_add_state(text, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(chip, chip_toggle_cb, LV_EVENT_VALUE_CHANGED, text);
    lv_obj_add_event_cb(chip, chip_toggle_cb, LV_EVENT_STYLE_CHANGED, text);
    if (cb)
        lv_obj_add_event_cb(chip, cb, LV_EVENT_CLICKED, user_data);
    return chip;
}

lv_obj_t *m3e_keyboard_create(lv_obj_t *parent, lv_obj_t *textarea) {
    lv_obj_t *kb = lv_keyboard_create(parent);
    lv_obj_set_size(kb, LV_PCT(100), m3e_scale_px(180));
    lv_obj_add_style(kb, m3e_bg_style(M3E_ROLE_SURFACE_CONTAINER), LV_PART_MAIN);
    lv_obj_add_style(kb, m3e_bg_style(M3E_ROLE_SURFACE_CONTAINER_HIGH), LV_PART_ITEMS);
    lv_obj_add_style(kb, m3e_fg_style(M3E_ROLE_ON_SURFACE), LV_PART_ITEMS);
    lv_obj_add_style(kb, m3e_fg_style(M3E_ROLE_ON_PRIMARY_CONTAINER),
                     LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_font(kb, m3e_font_resolve(&lv_font_montserrat_14), LV_PART_ITEMS);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    if (textarea)
        lv_keyboard_set_textarea(kb, textarea);
    return kb;
}
