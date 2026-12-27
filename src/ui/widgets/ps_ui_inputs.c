/*
 * Purpose: shared Material 3 inputs, slider, chip/filter bars, and progress indicators.
 * Ownership: widgets live in the caller's LVGL tree; state is widget-owned.
 * Thread/reentrancy: single UI thread only; value callbacks may delete widgets.
 * Allocation/lifetime: state freed on LV_EVENT_DELETE; timers deleted with widget.
 * Related: ui/widgets/ps_ui_inputs.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_ui_inputs.h"

#include "m3_tpl_loading_indicator.h"
#include "m3_tpl_progress.h"
#include "m3_tpl_slider.h"
#include "ui/ps_ui_m3.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>

static void inputs_pad_all(lv_obj_t *obj, int32_t value, lv_style_selector_t sel) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, value, sel);
}

static void inputs_pad_hor(lv_obj_t *obj, int32_t value, lv_style_selector_t sel) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, value, sel);
}

static void inputs_pad_ver(lv_obj_t *obj, int32_t value, lv_style_selector_t sel) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, value, sel);
}

/* ------------------------------------------------------------------------- */
/* Stepper                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    int32_t min, max, value, step;
    lv_obj_t *label;
} stepper_state_t;

typedef struct {
    stepper_state_t *st;
    int32_t sign;
} step_ctx_t;

static void stepper_refresh(stepper_state_t *st) {
    if (!st || !st->label)
        return;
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

static lv_obj_t *inputs_tonal_button_create(lv_obj_t *parent, const char *label) {
    if (!parent)
        return NULL;
    bool compact = ps_ui_m3_compact();
    lv_obj_t *btn = lv_button_create(parent);
    if (!btn)
        return NULL;
    lv_obj_set_scrollable(btn, false);
    ps_ui_m3_num(btn, LV_STYLE_MIN_HEIGHT, ps_ui_m3_scale_px(compact ? 32 : 44), 0);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, ps_ui_m3_scale_px(compact ? 40 : 64), 0);
    inputs_pad_hor(btn, ps_ui_m3_scale_px(compact ? 8 : 16), 0);
    inputs_pad_ver(btn, ps_ui_m3_scale_px(compact ? 4 : 8), 0);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(btn, ps_ui_m3_scale_px(compact ? 8 : 6));
    ps_ui_m3_apply_bg(btn, PS_UI_M3_ROLE_SECONDARY_CONTAINER);
    ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(btn, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_BORDER_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(btn, LV_STYLE_RADIUS, ps_ui_m3_scale_px(12), 0);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_80, LV_STATE_PRESSED);
    lv_obj_t *text = ps_ui_m3_label_create(btn, label, PS_UI_M3_TEXT_LABEL,
                                           PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
    if (!text) {
        lv_obj_delete(btn);
        return NULL;
    }
    if (compact)
        ps_ui_m3_ptr(text, LV_STYLE_TEXT_FONT, ps_ui_m3_font_resolve(ps_ui_m3_font_base(10)), 0);
    ps_ui_m3_num(text, LV_STYLE_TRANSLATE_Y,
                 ps_ui_m3_tokens_font_family() == PS_UI_M3_FONT_MONO ? 0 : 1, 0);
    lv_obj_center(text);
    ps_ui_m3_role(btn, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_PRIMARY, LV_STATE_CHECKED);
    ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_COVER, LV_STATE_CHECKED);
    ps_ui_m3_role(text, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_PRIMARY, LV_STATE_CHECKED);
    ps_ui_m3_role(btn, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_DISABLED);
    ps_ui_m3_num(btn, LV_STYLE_BG_OPA, (LV_OPA_COVER * 12 + 50) / 100, LV_STATE_DISABLED);
    ps_ui_m3_role(btn, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_DISABLED);
    ps_ui_m3_num(btn, LV_STYLE_BORDER_OPA, LV_OPA_20, LV_STATE_DISABLED);
    ps_ui_m3_num(btn, LV_STYLE_RECOLOR_OPA, LV_OPA_TRANSP, LV_STATE_DISABLED);
    ps_ui_m3_role(text, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_DISABLED);
    ps_ui_m3_num(text, LV_STYLE_TEXT_OPA, LV_OPA_70, LV_STATE_DISABLED);
    return btn;
}

static void add_step_button(lv_obj_t *row, stepper_state_t *st, const char *text, int32_t sign) {
    lv_obj_t *btn = inputs_tonal_button_create(row, text);
    if (!btn)
        return;
    lv_obj_set_size(btn, 48, 48);
    ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, 48, 0);
    lv_obj_set_ext_click_area(btn, 8);
    step_ctx_t *ctx = lv_malloc(sizeof(*ctx));
    if (!ctx)
        return;
    ctx->st = st;
    ctx->sign = sign;
    lv_obj_set_user_data(btn, ctx);
    if (!lv_obj_add_event_cb(btn, step_delete, LV_EVENT_DELETE, ctx)) {
        lv_obj_set_user_data(btn, NULL);
        lv_free(ctx);
        return;
    }
    lv_obj_add_event_cb(btn, step_click, LV_EVENT_CLICKED, ctx);
}

static void stepper_delete(lv_event_t *e) {
    lv_obj_t *row = lv_event_get_target(e);
    stepper_state_t *st = lv_event_get_user_data(e);
    if (row)
        lv_obj_set_user_data(row, NULL);
    if (st)
        lv_free(st);
}

lv_obj_t *ps_ui_m3_stepper_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value) {
    lv_obj_t *row = lv_obj_create(parent);
    if (!row)
        return NULL;
    lv_obj_set_scrollable(row, false);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    ps_ui_m3_num(row, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(row, LV_STYLE_BORDER_WIDTH, 0, 0);
    inputs_pad_all(row, 0, 0);
    ps_ui_m3_num(row, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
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
    st->label = NULL;
    lv_obj_set_user_data(row, st);
    if (!lv_obj_add_event_cb(row, stepper_delete, LV_EVENT_DELETE, st)) {
        lv_obj_set_user_data(row, NULL);
        lv_free(st);
        lv_obj_delete(row);
        return NULL;
    }

    add_step_button(row, st, "-", -1);
    st->label = ps_ui_m3_label_create(row, "", PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_ON_SURFACE);
    if (!st->label) {
        lv_obj_delete(row);
        return NULL;
    }
    lv_obj_set_width(st->label, 48);
    ps_ui_m3_num(st->label, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    add_step_button(row, st, "+", 1);
    stepper_refresh(st);
    return row;
}

void ps_ui_m3_stepper_set_value(lv_obj_t *stepper, int32_t value) {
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

int32_t ps_ui_m3_stepper_get_value(const lv_obj_t *stepper) {
    stepper_state_t *st = stepper ? lv_obj_get_user_data((lv_obj_t *)stepper) : NULL;
    return st ? st->value : 0;
}

void ps_ui_m3_stepper_set_step(lv_obj_t *stepper, int32_t step) {
    stepper_state_t *st = stepper ? lv_obj_get_user_data(stepper) : NULL;
    if (st && step > 0)
        st->step = step;
}

/* ------------------------------------------------------------------------- */
/* Chip bar and keyboard                                                     */
/* ------------------------------------------------------------------------- */

static void chip_indicator_tick(void *bar, int32_t value) {
    (void)value;
    lv_obj_invalidate(bar);
}

static void chip_indicator_draw(lv_event_t *e) {
    lv_obj_t *bar = lv_event_get_current_target(e);
    lv_anim_t *anim = lv_anim_get(bar, chip_indicator_tick);
    if (!anim)
        return;
    lv_obj_t *from = lv_obj_get_child(bar, (int32_t)(uintptr_t)lv_anim_get_user_data(anim));
    if (!from)
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
        lv_obj_t *to = lv_obj_get_child(bar, (int32_t)i);
        if (!lv_obj_has_state(to, LV_STATE_CHECKED))
            continue;
        lv_area_t a, b;
        lv_obj_get_coords(from, &a);
        lv_obj_get_coords(to, &b);
        int32_t t = LV_CLAMP(anim->current_value, 0, 1000);
        lv_area_t pill = {a.x1 + (b.x1 - a.x1) * t / 1000, a.y1 + (b.y1 - a.y1) * t / 1000,
                          a.x2 + (b.x2 - a.x2) * t / 1000, a.y2 + (b.y2 - a.y2) * t / 1000};
        lv_draw_rect_dsc_t dsc;
        lv_draw_rect_dsc_init(&dsc);
        dsc.bg_color = ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY_CONTAINER);
        dsc.bg_opa = LV_OPA_COVER;
        dsc.radius = lv_obj_get_style_radius(to, LV_PART_MAIN);
        lv_draw_rect(lv_event_get_layer(e), &dsc, &pill);
        break;
    }
}

static void chip_indicator_done(lv_anim_t *anim) {
    lv_obj_t *bar = anim->var;
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++)
        ps_ui_m3_num(lv_obj_get_child(bar, (int32_t)i), LV_STYLE_BG_OPA, LV_OPA_COVER,
                     LV_STATE_CHECKED);
    lv_obj_invalidate(bar);
}

void ps_ui_m3_chip_bar_select(lv_obj_t *bar, uint32_t previous, uint32_t active,
                              uint32_t duration) {
    if (!bar || active >= lv_obj_get_child_count(bar))
        return;
    lv_anim_delete(bar, chip_indicator_tick);
    bool animate = duration && previous != active && previous < lv_obj_get_child_count(bar);
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
        lv_obj_t *chip = lv_obj_get_child(bar, (int32_t)i);
        lv_obj_set_state(chip, LV_STATE_CHECKED, i == active);
        lv_obj_t *text = lv_obj_get_child(chip, 0);
        if (text)
            lv_obj_set_state(text, LV_STATE_CHECKED, i == active);
        ps_ui_m3_num(chip, LV_STYLE_BG_OPA, animate ? LV_OPA_TRANSP : LV_OPA_COVER,
                     LV_STATE_CHECKED);
    }
    if (!animate)
        return;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, bar);
    lv_anim_set_exec_cb(&anim, chip_indicator_tick);
    lv_anim_set_values(&anim, 0, 1000);
    lv_anim_set_duration(&anim, duration);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_user_data(&anim, (void *)(uintptr_t)previous);
    lv_anim_set_completed_cb(&anim, chip_indicator_done);
    if (!lv_anim_start(&anim))
        chip_indicator_done(&anim);
}

lv_obj_t *ps_ui_m3_chip_bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = lv_obj_create(parent);
    if (!bar)
        return NULL;
    lv_obj_set_scrollable(bar, false);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_m3_apply_bg(bar, PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_WIDTH, 1, 0);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_role(bar, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    ps_ui_m3_num(bar, LV_STYLE_RADIUS, 12, 0);
    ps_ui_m3_num(bar, LV_STYLE_CLIP_CORNER, 1, 0);
    inputs_pad_all(bar, 3, 0);
    ps_ui_m3_num(bar, LV_STYLE_PAD_COLUMN, 2, 0);
    ps_ui_m3_num(bar, LV_STYLE_PAD_ROW, 2, 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(bar, chip_indicator_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    return bar;
}

static void chip_toggle_cb(lv_event_t *e) {
    lv_obj_t *chip = lv_event_get_target(e);
    lv_obj_t *text = lv_event_get_user_data(e);
    if (!text)
        return;
    lv_obj_set_state(text, LV_STATE_CHECKED, lv_obj_has_state(chip, LV_STATE_CHECKED));
}

lv_obj_t *ps_ui_m3_chip_bar_add(lv_obj_t *bar, const char *label, bool selected, lv_event_cb_t cb,
                                void *user_data) {
    if (!bar)
        return NULL;
    lv_obj_t *chip = lv_button_create(bar);
    if (!chip)
        return NULL;
    lv_obj_set_scrollable(chip, false);
    lv_obj_set_checkable(chip, true);
    ps_ui_m3_num(chip, LV_STYLE_MIN_HEIGHT, 32, 0);
    lv_obj_set_ext_click_area(chip, 8);
    ps_ui_m3_num(chip, LV_STYLE_MIN_WIDTH, 0, 0);
    inputs_pad_hor(chip, ps_ui_m3_space(3), 0);
    inputs_pad_ver(chip, 2, 0);
    ps_ui_m3_num(chip, LV_STYLE_SHADOW_WIDTH, 0, 0);
    int32_t radius = lv_obj_get_style_radius(bar, 0) - lv_obj_get_style_pad_top(bar, 0) -
                     lv_obj_get_style_border_width(bar, 0);
    ps_ui_m3_num(chip, LV_STYLE_RADIUS, LV_MAX(0, radius), 0);
    ps_ui_m3_num(chip, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(chip, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(chip, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(chip, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUS_KEY);
    lv_obj_add_style(chip, ps_ui_m3_bg_style(PS_UI_M3_ROLE_PRIMARY_CONTAINER), LV_STATE_CHECKED);
    ps_ui_m3_num(chip, LV_STYLE_BG_OPA, LV_OPA_COVER, LV_STATE_CHECKED);
    ps_ui_m3_num(chip, LV_STYLE_RADIUS, LV_MAX(0, radius), LV_STATE_CHECKED);
    lv_obj_t *text = ps_ui_m3_label_create(chip, label ? label : "", PS_UI_M3_TEXT_BODY,
                                           PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    if (!text) {
        lv_obj_delete(chip);
        return NULL;
    }
    lv_obj_add_style(text, ps_ui_m3_fg_style(PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER), LV_STATE_CHECKED);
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

lv_obj_t *ps_ui_m3_keyboard_create(lv_obj_t *parent, lv_obj_t *textarea) {
    lv_obj_t *kb = lv_keyboard_create(parent);
    if (!kb)
        return NULL;
    lv_obj_set_size(kb, LV_PCT(100), ps_ui_m3_scale_px(180));
    lv_obj_add_style(kb, ps_ui_m3_bg_style(PS_UI_M3_ROLE_SURFACE_CONTAINER), LV_PART_MAIN);
    lv_obj_add_style(kb, ps_ui_m3_bg_style(PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH), LV_PART_ITEMS);
    lv_obj_add_style(kb, ps_ui_m3_fg_style(PS_UI_M3_ROLE_ON_SURFACE), LV_PART_ITEMS);
    lv_obj_add_style(kb, ps_ui_m3_fg_style(PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER),
                     LV_PART_ITEMS | LV_STATE_PRESSED);
    ps_ui_m3_ptr(kb, LV_STYLE_TEXT_FONT, ps_ui_m3_font_resolve(ps_ui_m3_font_base(14)),
                 LV_PART_ITEMS);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    if (textarea)
        lv_keyboard_set_textarea(kb, textarea);
    return kb;
}

/* ------------------------------------------------------------------------- */
/* Slider                                                                    */
/* ------------------------------------------------------------------------- */

typedef struct {
    m3_tpl_slider_state_t tpl;
    int32_t min, max, value;
    bool tracking;
} slider_state_t;

static void slider_event(lv_event_t *event);
static void slider_set_value(void *var, int32_t value);

static slider_state_t *slider_state(const lv_obj_t *slider) {
    lv_obj_t *obj = (lv_obj_t *)slider;
    if (!obj)
        return NULL;
    uint32_t count = lv_obj_get_event_count(obj);
    for (uint32_t i = 0; i < count; i++) {
        lv_event_dsc_t *event = lv_obj_get_event_dsc(obj, i);
        if (lv_event_dsc_get_cb(event) == slider_event)
            return lv_event_dsc_get_user_data(event);
    }
    return NULL;
}

bool ps_ui_m3_is_slider(const lv_obj_t *obj) {
    return slider_state(obj) != NULL;
}

static void slider_changed(float value, void *user) {
    slider_state_t *state = user;
    /* A tap sets the template target immediately. RELEASED starts the wrapper glide. */
    if (state->tpl.sliding)
        return;
    int64_t rounded = llroundf(value);
    int32_t next = (int32_t)LV_CLAMP(state->min, rounded, state->max);
    if (state->value != next) {
        lv_anim_delete(state->tpl.root, slider_set_value);
        state->value = next;
        lv_obj_send_event(state->tpl.root, LV_EVENT_VALUE_CHANGED, NULL);
    }
}

static m3_tpl_slider_cfg_t slider_config(slider_state_t *state, int32_t min, int32_t max,
                                         int32_t value) {
    state->min = LV_MIN(min, max);
    state->max = LV_MAX(min, max);
    state->value = LV_CLAMP(state->min, value, state->max);
    m3_tpl_slider_cfg_t cfg = {
        .min = (float)state->min,
        .max = (float)state->max,
        .value = (float)state->value,
        .step = 1.0f,
        .change = slider_changed,
        .user = state,
        .disabled = state->tpl.cfg.disabled,
    };
    if (cfg.max == cfg.min)
        cfg.max = nextafterf(cfg.min, INFINITY);
    return cfg;
}

static void slider_sync_value(slider_state_t *state, int32_t value) {
    m3_tpl_slider_cfg_t cfg = state->tpl.cfg;
    state->value = LV_CLAMP(state->min, value, state->max);
    cfg.value = (float)state->value;
    m3_tpl_slider_sync(&state->tpl, &cfg);
}

void ps_ui_m3_slider_set_value(lv_obj_t *slider, int32_t value) {
    slider_state_t *state = slider_state(slider);
    if (state) {
        lv_anim_delete(slider, slider_set_value);
        slider_sync_value(state, value);
    }
}

void ps_ui_m3_slider_set_range(lv_obj_t *slider, int32_t min, int32_t max, int32_t value) {
    slider_state_t *state = slider_state(slider);
    if (state) {
        lv_anim_delete(slider, slider_set_value);
        m3_tpl_slider_cfg_t cfg = slider_config(state, min, max, value);
        m3_tpl_slider_sync(&state->tpl, &cfg);
    }
}

int32_t ps_ui_m3_slider_get_value(const lv_obj_t *slider) {
    const slider_state_t *state = slider_state(slider);
    return state ? state->value : 0;
}

static int32_t slider_ease_out(const lv_anim_t *a) {
    double t = a->duration > 0 ? (double)LV_CLAMP(0, a->act_time, a->duration) / a->duration : 1.0;
    double rest = 1.0 - t;
    double fraction = 1.0 - rest * rest * rest;
    return (int32_t)llround(a->start_value + ((double)a->end_value - a->start_value) * fraction);
}

static lv_result_t slider_notify_value(lv_obj_t *slider, int32_t value) {
    slider_state_t *state = slider_state(slider);
    if (!state || state->value == value)
        return LV_RESULT_OK;
    slider_sync_value(state, value);
    return lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, NULL);
}

static void slider_set_value(void *var, int32_t value) {
    (void)slider_notify_value(var, value);
}

static void slider_glide_done(lv_anim_t *anim) {
    lv_obj_send_event(anim->var, LV_EVENT_READY, NULL);
}

static void slider_finish_value(lv_obj_t *slider, int32_t target) {
    if (slider_notify_value(slider, target) == LV_RESULT_OK)
        lv_obj_send_event(slider, LV_EVENT_READY, NULL);
}

void ps_ui_m3_slider_animate_to(lv_obj_t *slider, int32_t target, uint32_t duration_ms) {
    slider_state_t *state = slider_state(slider);
    if (!state)
        return;
    int32_t start = state->value;
    target = LV_CLAMP(state->min, target, state->max);
    lv_anim_delete(slider, slider_set_value);
    if (start == target) {
        lv_obj_send_event(slider, LV_EVENT_READY, NULL);
        return;
    }
    if (!duration_ms || ps_ui_m3_frozen() || ps_ui_m3_motion_mode() == PS_UI_M3_MOTION_OFF) {
        slider_finish_value(slider, target);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, slider);
    lv_anim_set_exec_cb(&a, slider_set_value);
    lv_anim_set_values(&a, start, target);
    lv_anim_set_duration(&a, duration_ms);
    lv_anim_set_path_cb(&a, slider_ease_out);
    lv_anim_set_completed_cb(&a, slider_glide_done);
    lv_anim_set_early_apply(&a, false);
    if (!lv_anim_start(&a))
        slider_finish_value(slider, target);
}

bool ps_ui_m3_slider_is_animating(lv_obj_t *slider) {
    return slider && lv_anim_get(slider, slider_set_value);
}

int32_t ps_ui_m3_slider_get_target(lv_obj_t *slider) {
    lv_anim_t *anim = slider ? lv_anim_get(slider, slider_set_value) : NULL;
    return anim ? anim->end_value : ps_ui_m3_slider_get_value(slider);
}

static void slider_draw_track(lv_event_t *event, const m3_tpl_slider_state_t *tpl) {
    /* The pinned template draws a 6 dp gap. Use its handle and stop-dot layout
     * with PicoScreen's 4 dp track gap. */
    lv_area_t root, handle;
    lv_obj_get_coords(tpl->root, &root);
    lv_obj_get_coords(tpl->handle, &handle);
    m3_density_t density = tpl->ctx->density;
    int32_t gap = m3_dp(density, 4.0f);
    int32_t height = LV_MIN(m3_dp(density, 16.0f), lv_area_get_height(&handle));
    int32_t top = handle.y1 + lv_area_get_height(&handle) / 2 - height / 2;
    lv_area_t active = {root.x1, top, handle.x1 - gap - 1, top + height - 1};
    lv_area_t inactive = {handle.x2 + gap + 1, top, root.x2, top + height - 1};
    const m3_colors_t *colors = &tpl->ctx->colors;
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.radius = m3_dp(density, 8.0f);
    rect.bg_color = tpl->cfg.disabled ? colors->on_surface : colors->primary;
    rect.bg_opa = (lv_opa_t)(tpl->cfg.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER);
    lv_layer_t *layer = lv_event_get_layer(event);
    if (height > 0 && active.x1 <= active.x2)
        lv_draw_rect(layer, &rect, &active);
    rect.bg_color = tpl->cfg.disabled ? colors->on_surface : colors->secondary_container;
    rect.bg_opa = (lv_opa_t)(tpl->cfg.disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER);
    if (height > 0 && inactive.x1 <= inactive.x2)
        lv_draw_rect(layer, &rect, &inactive);
}

static void slider_settle_effects(m3_tpl_slider_state_t *tpl) {
    if (!tpl->ticking || !ps_ui_m3_motion_suspended())
        return;
    lv_timer_pause(tpl->clock);
    tpl->ticking = false;
    tpl->ripple.active = false;
    if (tpl->ripple.dot)
        lv_obj_set_hidden(tpl->ripple.dot, true);
    m3_spring_target(&tpl->handle_width, tpl->handle_width.target, M3_REDUCED, M3_FAST_EFFECTS);
    m3_tpl_slider_sync(tpl, &tpl->cfg);
}

static void slider_pre_event(lv_event_t *event) {
    lv_obj_t *slider = lv_event_get_current_target(event);
    if (lv_event_get_target(event) != slider)
        return;
    slider_state_t *state = lv_event_get_user_data(event);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DRAW_MAIN:
        slider_draw_track(event, &state->tpl);
        lv_event_stop_processing(event);
        break;
    case LV_EVENT_DELETE:
        lv_anim_delete(slider, slider_set_value);
        ps_ui_m3_untrack_timer(state->tpl.clock);
        break;
    case LV_EVENT_PRESSED: {
        lv_indev_t *indev = lv_event_get_indev(event);
        state->tracking = indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER;
        if (state->tracking)
            lv_anim_delete(slider, slider_set_value);
        break;
    }
    case LV_EVENT_PRESSING:
    case LV_EVENT_RELEASED: {
        lv_indev_t *indev = lv_event_get_indev(event);
        if (state->tracking && indev && lv_indev_get_scroll_obj(indev)) {
            lv_event_stop_processing(event);
            lv_obj_send_event(slider, LV_EVENT_PRESS_LOST, indev);
        }
        break;
    }
    default:
        break;
    }
}

static void slider_event(lv_event_t *event) {
    lv_obj_t *slider = lv_event_get_current_target(event);
    if (lv_event_get_target(event) != slider)
        return;
    slider_state_t *state = lv_event_get_user_data(event);
    m3_tpl_slider_state_t *tpl = &state->tpl;
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DELETE:
        /* The template's earlier DELETE handler has already cleared its root and timer. */
        m3_tpl_slider_destroy(tpl);
        lv_free(state);
        break;
    case LV_EVENT_STATE_CHANGED: {
        bool disabled = lv_obj_has_state(slider, LV_STATE_DISABLED);
        if (disabled != tpl->cfg.disabled) {
            m3_tpl_slider_cfg_t cfg = tpl->cfg;
            cfg.disabled = disabled;
            if (disabled) {
                lv_anim_delete(slider, slider_set_value);
                state->tracking = false;
                lv_obj_set_scroll_chain_ver(slider, true);
            }
            m3_tpl_slider_sync(tpl, &cfg);
            slider_settle_effects(tpl);
            if (disabled)
                lv_obj_remove_state(slider, LV_STATE_PRESSED);
        }
        break;
    }
    case LV_EVENT_PRESSED:
        slider_settle_effects(tpl);
        break;
    case LV_EVENT_PRESSING:
        if (tpl->dragging)
            lv_obj_set_scroll_chain_ver(slider, false);
        break;
    case LV_EVENT_PRESS_LOST:
        state->tracking = false;
        lv_obj_set_scroll_chain_ver(slider, true);
        slider_settle_effects(tpl);
        break;
    case LV_EVENT_RELEASED:
        if (!state->tracking)
            break;
        state->tracking = false;
        lv_obj_set_scroll_chain_ver(slider, true);
        slider_settle_effects(tpl);
        if (tpl->sliding) {
            int64_t target = llroundf(tpl->cfg.value);
            int32_t value = (int32_t)LV_CLAMP(state->min, target, state->max);
            slider_sync_value(state, state->value);
            ps_ui_m3_slider_animate_to(slider, value, 240);
        } else {
            lv_obj_send_event(slider, LV_EVENT_READY, NULL);
        }
        break;
    default:
        break;
    }
}

lv_obj_t *ps_ui_m3_slider_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value) {
    slider_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    m3_tpl_slider_cfg_t cfg = slider_config(state, min, max, value);
    lv_obj_t *slider = m3_tpl_slider_create(parent, ps_ui_m3_context(), &state->tpl, &cfg);
    if (!slider) {
        lv_free(state);
        return NULL;
    }
    if (lv_obj_get_event_count(slider) == 0) {
        lv_timer_delete(state->tpl.clock);
        m3_tpl_slider_destroy(&state->tpl);
        lv_free(state);
        return NULL;
    }
    if (!lv_obj_add_event_cb(slider, slider_pre_event, LV_EVENT_ALL | LV_EVENT_PREPROCESS, state) ||
        !lv_obj_add_event_cb(slider, slider_event, LV_EVENT_ALL, state)) {
        m3_tpl_slider_destroy(&state->tpl);
        lv_free(state);
        return NULL;
    }
    ps_ui_m3_track_timer(state->tpl.clock);
    lv_obj_set_height(slider, m3_dp(state->tpl.ctx->density, 48.0f));
    lv_obj_set_scroll_chain_hor(slider, false);
    return slider;
}

lv_obj_t *ps_ui_m3_slider_safe_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value) {
    if (!parent)
        return NULL;
    lv_obj_t *wrapper = lv_obj_create(parent);
    if (!wrapper)
        return NULL;
    lv_obj_remove_style_all(wrapper);
    lv_obj_set_scrollable(wrapper, false);
    lv_obj_set_clickable(wrapper, false);
    lv_obj_set_size(wrapper, LV_PCT(100), LV_SIZE_CONTENT);
    inputs_pad_hor(wrapper, ps_ui_m3_scale_px(8), 0);
    lv_obj_t *slider = ps_ui_m3_slider_create(wrapper, min, max, value);
    if (!slider) {
        lv_obj_delete(wrapper);
        return NULL;
    }
    return slider;
}

/* ------------------------------------------------------------------------- */
/* Progress and loading indicators                                           */
/* ------------------------------------------------------------------------- */

typedef struct {
    m3_tpl_progress_state_t tpl;
    int32_t percent;
    bool wavy, paused;
} progress_state_t;

static bool indicator_motion_enabled(const lv_obj_t *obj) {
    return !ps_ui_m3_motion_suspended() && ps_ui_m3_context()->motion != M3_REDUCED &&
           lv_obj_is_visible(obj);
}

static bool indicator_watch(lv_obj_t *obj, lv_event_cb_t refresh, void *state) {
    lv_display_t *display = lv_obj_get_display(obj);
    /* The motion bridge sends REFRESH on policy changes. REFR_READY also catches
     * visibility changes after layout without polling from a second timer. */
    return lv_display_add_event_cb(display, refresh, LV_EVENT_REFRESH, state) &&
           lv_display_add_event_cb(display, refresh, LV_EVENT_REFR_READY, state);
}

static void indicator_unwatch(lv_event_t *event, lv_event_cb_t refresh) {
    lv_obj_t *obj = lv_event_get_current_target(event);
    lv_display_remove_event_cb_with_user_data(lv_obj_get_display(obj), refresh,
                                              lv_event_get_user_data(event));
}

static progress_state_t *progress_state(const lv_obj_t *obj) {
    return obj ? lv_obj_get_user_data((lv_obj_t *)obj) : NULL;
}

static void progress_sync(progress_state_t *state) {
    m3_tpl_progress_cfg_t cfg = state->tpl.cfg;
    cfg.wavy = state->wavy && !state->paused && state->percent > 0 &&
               ps_ui_m3_decorations_enabled() && indicator_motion_enabled(state->tpl.root);
    cfg.value = (float)state->percent / 100.0f;
    if (cfg.value == state->tpl.cfg.value && cfg.wavy == state->tpl.cfg.wavy)
        return;

    /* Model updates take effect immediately. Only the wave phase animates. */
    state->tpl.value = (m3_spring_t){.position = cfg.value, .target = cfg.value};
    m3_tpl_progress_sync(&state->tpl, &cfg);
}

static void progress_refresh(lv_event_t *event) {
    progress_sync(lv_event_get_user_data(event));
}

static void progress_delete(lv_event_t *event) {
    progress_state_t *state = lv_event_get_user_data(event);
    if (state->wavy)
        indicator_unwatch(event, progress_refresh);
    lv_obj_set_user_data(lv_event_get_current_target(event), NULL);
    /* The template's earlier DELETE handler has already cleared its root and clock. */
    m3_tpl_progress_destroy(&state->tpl);
    lv_free(state);
}

static lv_obj_t *progress_create(lv_obj_t *parent, m3_progress_variant_t variant, int32_t percent,
                                 bool wavy) {
    progress_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    state->percent = LV_CLAMP(0, percent, 100);
    state->wavy = wavy;
    const m3_tpl_progress_cfg_t cfg = {
        .variant = variant,
        .value = (float)state->percent / 100.0f,
    };
    lv_obj_t *obj = m3_tpl_progress_create(parent, ps_ui_m3_context(), &state->tpl, &cfg);
    /* The template registers draw and delete handlers. Its clock starts only
     * after the wrapper has installed its own cleanup. */
    if (!obj || lv_obj_get_event_count(obj) != 2 ||
        !lv_obj_add_event_cb(obj, progress_delete, LV_EVENT_DELETE, state)) {
        m3_tpl_progress_destroy(&state->tpl);
        lv_free(state);
        return NULL;
    }
    lv_obj_set_user_data(obj, state);
    if (wavy && !indicator_watch(obj, progress_refresh, state)) {
        lv_obj_delete(obj);
        return NULL;
    }
    return obj;
}

static void progress_set_value(lv_obj_t *obj, int32_t percent) {
    progress_state_t *state = progress_state(obj);
    if (!state)
        return;
    percent = LV_CLAMP(0, percent, 100);
    if (state->percent == percent)
        return;
    state->percent = percent;
    progress_sync(state);
    if (state->tpl.cfg.variant == M3_PROGRESS_CIRCULAR) {
        lv_obj_t *label = lv_obj_get_child_by_type(obj, 0, &lv_label_class);
        if (label)
            lv_label_set_text_fmt(label, "%d%%", (int)percent);
    }
}

static int32_t progress_value(const lv_obj_t *obj) {
    const progress_state_t *state = progress_state(obj);
    return state ? state->percent : 0;
}

static void progress_bound_value(lv_observer_t *observer, lv_subject_t *subject) {
    progress_set_value(lv_observer_get_target(observer), lv_subject_get_int(subject));
}

static void progress_bind_value(lv_obj_t *obj, lv_subject_t *subject) {
    if (obj && subject)
        lv_subject_add_observer_obj(subject, progress_bound_value, obj, NULL);
}

lv_obj_t *ps_ui_m3_ring_create_variant(lv_obj_t *parent, int32_t size, bool wavy) {
    lv_obj_t *ring = progress_create(parent, M3_PROGRESS_CIRCULAR, 0, wavy);
    if (!ring)
        return NULL;

    size = LV_MAX(size, 56);
    ps_ui_m3_num(ring, LV_STYLE_MIN_WIDTH, size, 0);
    ps_ui_m3_num(ring, LV_STYLE_MIN_HEIGHT, size, 0);
    lv_obj_t *label =
        ps_ui_m3_label_create(ring, "0%", PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_ON_SURFACE);
    if (!label) {
        lv_obj_delete(ring);
        return NULL;
    }
    lv_obj_set_clickable(label, false);
    lv_obj_center(label);
    return ring;
}

lv_obj_t *ps_ui_m3_ring_create(lv_obj_t *parent, int32_t size) {
    return ps_ui_m3_ring_create_variant(parent, size, false);
}

void ps_ui_m3_ring_bind_value(lv_obj_t *ring, lv_subject_t *subject) {
    progress_bind_value(ring, subject);
}

void ps_ui_m3_ring_set_value(lv_obj_t *ring, int32_t percent) {
    progress_set_value(ring, percent);
}

int32_t ps_ui_m3_ring_value(const lv_obj_t *ring) {
    return progress_value(ring);
}

lv_obj_t *ps_ui_m3_bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = progress_create(parent, M3_PROGRESS_LINEAR, 0, false);
    if (bar) {
        lv_obj_set_width(bar, LV_PCT(100));
        ps_ui_m3_num(bar, LV_STYLE_MIN_HEIGHT, 10, 0);
    }
    return bar;
}

void ps_ui_m3_bar_set_value(lv_obj_t *bar, int32_t percent) {
    progress_set_value(bar, percent);
}

int32_t ps_ui_m3_bar_value(const lv_obj_t *bar) {
    return progress_value(bar);
}

lv_obj_t *ps_ui_m3_wavy_progress_create(lv_obj_t *parent, int32_t percent) {
    lv_obj_t *obj = progress_create(parent, M3_PROGRESS_LINEAR, percent, true);
    if (obj) {
        lv_obj_set_width(obj, LV_PCT(100));
        ps_ui_m3_num(obj, LV_STYLE_MIN_HEIGHT, ps_ui_m3_scale_px(20), 0);
    }
    return obj;
}

void ps_ui_m3_wavy_progress_set_value(lv_obj_t *obj, int32_t percent) {
    progress_set_value(obj, percent);
}

void ps_ui_m3_wavy_progress_set_paused(lv_obj_t *obj, bool paused) {
    progress_state_t *state = progress_state(obj);
    if (!state || state->paused == paused)
        return;
    state->paused = paused;
    progress_sync(state);
}

void ps_ui_m3_wavy_progress_bind_value(lv_obj_t *obj, lv_subject_t *subject) {
    progress_bind_value(obj, subject);
}

static void loading_refresh(lv_event_t *event) {
    m3_tpl_loading_indicator_state_t *state = lv_event_get_user_data(event);
    m3_tpl_loading_indicator_cfg_t cfg = state->cfg;
    cfg.reduced_motion = !indicator_motion_enabled(state->root);
    if (cfg.reduced_motion != state->cfg.reduced_motion)
        m3_tpl_loading_indicator_sync(state, &cfg);
}

static void loading_delete(lv_event_t *event) {
    m3_tpl_loading_indicator_state_t *state = lv_event_get_user_data(event);
    indicator_unwatch(event, loading_refresh);
    /* The template releases its clock, mask and scanline before this handler. */
    m3_tpl_loading_indicator_destroy(state);
    lv_free(state);
}

lv_obj_t *ps_ui_m3_loading_indicator_create(lv_obj_t *parent, bool contained) {
    if (!parent)
        return NULL;
    m3_tpl_loading_indicator_state_t *state = lv_malloc(sizeof(*state));
    if (!state)
        return NULL;
    const m3_tpl_loading_indicator_cfg_t cfg = {
        .variant = contained ? M3_LOADING_INDICATOR_CONTAINED : M3_LOADING_INDICATOR_PLAIN,
        .reduced_motion = true,
    };
    lv_obj_t *obj = m3_tpl_loading_indicator_create(parent, ps_ui_m3_context(), state, &cfg);
    if (!obj || lv_obj_get_event_count(obj) != 2 ||
        !lv_obj_add_event_cb(obj, loading_delete, LV_EVENT_DELETE, state)) {
        if (obj)
            m3_tpl_loading_indicator_destroy(state);
        /* If LVGL rejected the template's DELETE handler, it could not free these. */
        lv_free(state->mask);
        lv_free(state->scanline);
        lv_free(state);
        return NULL;
    }
    if (!indicator_watch(obj, loading_refresh, state)) {
        lv_obj_delete(obj);
        return NULL;
    }
    return obj;
}
