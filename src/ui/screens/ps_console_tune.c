/*
 * Purpose: Builds the Console "Tune" pane with live speed, flow and Z-offset steppers.
 * Ownership: Widgets are created under the Console pane parent owned by ps_console.c.
 * Threading: Single UI thread; intents are queued, never sent from here.
 * Lifetime: Widgets are LVGL-owned; the pane is destroyed with the Console screen.
 * Related: ui/screens/ps_console.c, core/ps_intent.h, ui/ps_ui_util.h
 */
#include <stdint.h>
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static uint8_t clamp_percent(int32_t value) {
    if (value < 1)
        return 1;
    if (value > 200)
        return 200;
    return (uint8_t)value;
}

static void tune_step(lv_event_t *e) {
    int32_t code = (int32_t)(intptr_t)lv_event_get_user_data(e);
    int32_t speed = lv_subject_get_int(ps_subj_speed);
    int32_t flow = lv_subject_get_int(ps_subj_flow);
    switch (code) {
    case 0:
        (void)ps_ui_intent_submit(ps_intent_tune_speed(clamp_percent(speed - 5)));
        break;
    case 1:
        (void)ps_ui_intent_submit(ps_intent_tune_speed(clamp_percent(speed + 5)));
        break;
    case 2:
        (void)ps_ui_intent_submit(ps_intent_tune_flow(clamp_percent(flow - 2)));
        break;
    case 3:
        (void)ps_ui_intent_submit(ps_intent_tune_flow(clamp_percent(flow + 2)));
        break;
    default:
        (void)ps_ui_intent_submit(ps_intent_zoffset(code == 4 ? -0.02f : 0.02f));
        break;
    }
}

static void step_button(lv_obj_t *row, const char *label, int32_t code) {
    lv_obj_t *btn = m3e_button_create(row, label, M3E_BUTTON_OUTLINED);
    lv_obj_set_size(btn, 34, 34);
    ps_ui_dense(btn);
    lv_obj_add_event_cb(btn, tune_step, LV_EVENT_CLICKED, (void *)(intptr_t)code);
}

static void tune_row(lv_obj_t *parent, const char *label, lv_subject_t *subject, const char *fmt,
                     int32_t down_code) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_label(row, label, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_t *controls = ps_ui_row(row);
    ps_ui_pad(controls, 0, 0, m3e_space(1));
    step_button(controls, "-", down_code);
    lv_obj_t *value =
        ps_ui_chip(controls, "", M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER);
    lv_label_bind_text(value, subject, fmt);
    step_button(controls, "+", down_code + 1);
}

lv_obj_t *ps_console_tune_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(2), 0);

    ps_card_parts tune = ps_ui_card(pane, "Tune while printing", M3E_CARD_STANDARD);
    lv_obj_set_width(tune.card, LV_PCT(100));
    tune_row(tune.body, "Speed factor", ps_subj_speed, "%d%%", 0);
    tune_row(tune.body, "Flow rate", ps_subj_flow, "%d%%", 2);
    tune_row(tune.body, "Z-offset", ps_subj_zoffset, "%d", 4);

    bool kalico = ctx->guard.firmware == PS_FIRMWARE_KALICO;
    ps_card_parts pid = ps_ui_card(pane, kalico ? "Kalico MPC" : "Klipper PID", M3E_CARD_STANDARD);
    lv_obj_set_width(pid.card, LV_PCT(100));
    char text[96];
    snprintf(text, sizeof(text), "%d C / %d C target - %s", ctx->model->pid_temp,
             ctx->model->pid_target, kalico ? "feedforward presets" : "classic PID");
    lv_obj_t *label = ps_ui_label(pid.body, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(label);
    return pane;
}
