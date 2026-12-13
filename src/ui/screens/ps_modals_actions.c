/*
 * Purpose: Action modals (motion, preheat, light, fans, alerts) for the Home grid.
 * Ownership: Each function creates one modal subtree under the given layer parent.
 * Threading: Single UI thread; callbacks submit intents through ps_ui_intent_submit.
 * Lifetime: Modal objects self-delete on close; callbacks carry no heap state.
 * Related: ui/screens/ps_modals.c, ui/screens/ps_modals.h
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static void close_modal(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

void ps_toast(lv_obj_t *parent, const char *text) {
    m3e_toast_create(parent, text, 2200);
}

static void motion_jog(lv_event_t *e) {
    uintptr_t code = (uintptr_t)lv_event_get_user_data(e);
    int axis = (int)(code >> 2);
    char name = (char)('X' + axis);
    float delta = (code & 2u) ? 1.0f : 10.0f;
    if (code & 1u)
        delta = -delta;
    uint32_t feedrate = name == 'Z' ? 600u : 3000u;
    (void)ps_ui_intent_submit(ps_intent_jog(name, delta, feedrate));
}

static void motion_home(lv_event_t *e) {
    (void)ps_ui_intent_submit(ps_intent_home((ps_home_axes)(uintptr_t)lv_event_get_user_data(e)));
}

static void motors_off_confirmed(void *user_data) {
    (void)user_data;
    (void)ps_ui_intent_submit(ps_intent_motors_off());
}

static void motion_motors_off(lv_event_t *e) {
    m3e_confirm_dialog(ps_ui_layer(), "Motors off", "Disable stepper motors?", "Motors off",
                       "Cancel", motors_off_confirmed, NULL);
    (void)e;
}

static int s_extrude_delta;

static void extrude_confirmed(void *user_data) {
    (void)user_data;
    (void)ps_ui_intent_submit(ps_intent_extrude(0, (float)s_extrude_delta, 5.0f));
}

static void motion_extrude(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    s_extrude_delta = (int)(intptr_t)lv_event_get_user_data(e);
    if (model && model->snap.hotend.current_c < PS_INTENT_MIN_EXTRUDE_C) {
        m3e_confirm_dialog(ps_ui_layer(), "Cold extrude", "Nozzle is below 170 C. Extrude anyway?",
                           "Extrude", "Cancel", extrude_confirmed, NULL);
        return;
    }
    extrude_confirmed(NULL);
}

static lv_obj_t *action_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb,
                               uintptr_t code) {
    lv_obj_t *button = m3e_button_create(parent, text, M3E_BUTTON_OUTLINED);
    ps_ui_dense(button);
    lv_obj_set_height(button, 36);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_width(button, 0);
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, (void *)code);
    return button;
}

void ps_modal_motion(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    static const char AXES[] = "XYZ";
    (void)ctx;
    lv_obj_t *dialog = m3e_modal_create(parent, "Move / Home");
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_t *home = ps_ui_caption(body, "HOME", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(home, LV_PCT(100));
    lv_obj_t *home_row = ps_ui_row(body);
    lv_obj_set_width(home_row, LV_PCT(100));
    action_button(home_row, "X", motion_home, (uintptr_t)PS_HOME_X);
    action_button(home_row, "Y", motion_home, (uintptr_t)PS_HOME_Y);
    action_button(home_row, "Z", motion_home, (uintptr_t)PS_HOME_Z);
    action_button(home_row, "All", motion_home, (uintptr_t)PS_HOME_ALL);
    action_button(home_row, "Off", motion_motors_off, 0);

    lv_obj_t *jog = ps_ui_caption(body, "JOG 10 / 1 MM", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(jog, LV_PCT(100));
    for (int axis = 0; axis < 3; axis++) {
        char label[4];
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        snprintf(label, sizeof(label), "%c", AXES[axis]);
        lv_obj_t *name = ps_ui_label(row, label, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_obj_set_width(name, 18);
        action_button(row, "-10", motion_jog, (uintptr_t)((axis << 2) | 1));
        action_button(row, "+10", motion_jog, (uintptr_t)((axis << 2) | 0));
        action_button(row, "-1", motion_jog, (uintptr_t)((axis << 2) | 3));
        action_button(row, "+1", motion_jog, (uintptr_t)((axis << 2) | 2));
    }

    lv_obj_t *extrude = ps_ui_caption(body, "EXTRUDER", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(extrude, LV_PCT(100));
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    action_button(row, "Extrude 10", motion_extrude, 10);
    action_button(row, "Retract 10", motion_extrude, (uintptr_t)-10);

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_add_event_cb(m3e_button_create(footer, "Close", M3E_BUTTON_TONAL), close_modal,
                        LV_EVENT_CLICKED, dialog);
}

static uint8_t s_preset;

static void preheat_chip(lv_event_t *e) {
    s_preset = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
}

static void preheat_apply(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_preheat(s_preset));
}

void ps_modal_preheat(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    lv_obj_t *dialog = m3e_modal_create(parent, "Preheat");
    lv_obj_t *body = m3e_modal_body(dialog);
    s_preset = 0;
    lv_obj_t *chips = m3e_chip_bar_create(body);
    lv_obj_set_width(chips, LV_PCT(100));
    m3e_chip_bar_add(chips, "PLA 205/60", true, preheat_chip, (void *)(uintptr_t)0);
    m3e_chip_bar_add(chips, "PETG 240/80", false, preheat_chip, (void *)(uintptr_t)1);
    m3e_chip_bar_add(chips, "ABS 260/100", false, preheat_chip, (void *)(uintptr_t)2);
    m3e_chip_bar_add(chips, "TPU 230/50", false, preheat_chip, (void *)(uintptr_t)3);
    lv_obj_t *note =
        ps_ui_caption(body, "Applies toolhead and bed targets", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(note, LV_PCT(100));

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, preheat_apply, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
}

static void light_quick(lv_event_t *e) {
    lv_obj_t *slider = lv_event_get_user_data(e);
    int32_t value = (int32_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    m3e_slider_set_value(slider, value);
}

static void light_apply(lv_event_t *e) {
    lv_obj_t *slider = lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_light(0, (uint8_t)m3e_slider_get_value(slider)));
}

void ps_modal_light(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    lv_obj_t *dialog = m3e_modal_create(parent, "Light");
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_t *caption = ps_ui_caption(body, "BRIGHTNESS", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    int pct = lv_subject_get_int(ps_subj_light_pct);
    if (pct <= 0)
        pct = 50;
    lv_obj_t *slider = m3e_slider_create(body, 0, 100, pct);
    lv_obj_set_width(slider, LV_PCT(100));
    lv_obj_t *quick = ps_ui_row(body);
    lv_obj_set_width(quick, LV_PCT(100));
    const char *labels[] = {"0%", "50%", "100%"};
    const uintptr_t values[] = {0, 50, 100};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = m3e_button_create(quick, labels[i], M3E_BUTTON_TONAL);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_width(btn, 0);
        lv_obj_set_height(btn, 36);
        ps_ui_dense(btn);
        lv_obj_set_height(btn, 36);
        lv_obj_set_user_data(btn, (void *)values[i]);
        lv_obj_add_event_cb(btn, light_quick, LV_EVENT_CLICKED, slider);
    }
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(apply, light_apply, LV_EVENT_CLICKED, slider);
    lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
}

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *sliders[PS_UI_FANS_MAX];
    uint8_t count;
} fan_state;

static fan_state *s_fans;

static void fans_delete(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
    s_fans = NULL;
}

static lv_obj_t *fan_row(lv_obj_t *body, const char *name, int32_t value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *label = ps_ui_label(row, name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
    lv_obj_t *slider = m3e_slider_create(body, 0, 100, value);
    lv_obj_set_width(slider, LV_PCT(100));
    return slider;
}

static void fans_apply(lv_event_t *e) {
    (void)e;
    if (!s_fans)
        return;
    for (uint8_t i = 0; i < s_fans->count; i++)
        (void)ps_ui_intent_submit(
            ps_intent_fan(i, (uint8_t)m3e_slider_get_value(s_fans->sliders[i])));
}

void ps_modal_fans(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (s_fans)
        return;
    lv_obj_t *dialog = m3e_modal_create(parent, "Fans");
    lv_obj_t *body = m3e_modal_body(dialog);
    fan_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->count = ctx->model->fan_count > PS_UI_FANS_MAX ? PS_UI_FANS_MAX : ctx->model->fan_count;
    s_fans = st;
    lv_obj_set_user_data(dialog, st);
    lv_obj_add_event_cb(dialog, fans_delete, LV_EVENT_DELETE, st);
    if (st->count == 0)
        ps_ui_label(body, "No controllable fans", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    else {
        st->sliders[0] = fan_row(body, "Part cooling", ctx->model->fans[0]);
        if (st->count > 1)
            st->sliders[1] = fan_row(body, "Aux fan", ctx->model->fans[1]);
        if (st->count > 2)
            st->sliders[2] = fan_row(body, "Chamber fan", ctx->model->fans[2]);
    }
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, st->count ? "Cancel" : "Close", M3E_BUTTON_TEXT);
    lv_obj_add_event_cb(cancel, close_modal, LV_EVENT_CLICKED, dialog);
    if (st->count) {
        lv_obj_t *apply = m3e_button_create(footer, "Apply", M3E_BUTTON_FILLED);
        lv_obj_add_event_cb(apply, fans_apply, LV_EVENT_CLICKED, dialog);
        lv_obj_add_event_cb(apply, close_modal, LV_EVENT_CLICKED, dialog);
    }
}

void ps_modal_alerts(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = m3e_modal_create(parent, "Alerts");
    lv_obj_t *body = m3e_modal_body(dialog);
    if (ctx->model->alert_count == 0)
        ps_ui_label(body, "No active alerts", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    for (uint8_t i = 0; i < ctx->model->alert_count && i < PS_UI_ALERTS_MAX; i++) {
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        ps_ui_dot(row, M3E_ROLE_ERROR, 8);
        lv_obj_t *label =
            ps_ui_label(row, ctx->model->alerts[i], M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_obj_set_flex_grow(label, 1);
        ps_ui_fit(label);
    }
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *close = m3e_button_create(footer, "Acknowledge", M3E_BUTTON_TONAL);
    lv_obj_add_event_cb(close, close_modal, LV_EVENT_CLICKED, dialog);
}
