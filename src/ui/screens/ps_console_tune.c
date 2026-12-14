/*
 * Purpose: Builds the Console "Tune" pane with live speed, flow, Z-offset and MPC cards.
 * Ownership: Widgets are created under the Console pane parent owned by ps_console.c.
 * Threading: Single UI thread; intents are queued, never sent from here.
 * Lifetime: Widgets are LVGL-owned; the pane is destroyed with the Console screen.
 * Related: ui/screens/ps_console.c, core/ps_intent.h, ui/ps_ui_util.h
 */
#include <stdint.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static uint8_t clamp_percent(int32_t value) {
    if (value < 1)
        return 1;
    if (value > (int32_t)PS_INTENT_MAX_PERCENT)
        return (uint8_t)PS_INTENT_MAX_PERCENT;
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
        (void)ps_ui_intent_submit(ps_intent_tune_flow(clamp_percent(flow - 5)));
        break;
    case 3:
        (void)ps_ui_intent_submit(ps_intent_tune_flow(clamp_percent(flow + 5)));
        break;
    default:
        (void)ps_ui_intent_submit(ps_intent_zoffset(code == 4 ? -0.02f : 0.02f));
        break;
    }
}

static void step_button(lv_obj_t *row, const char *label, int32_t code) {
    lv_obj_t *btn = m3e_button_create(row, label, M3E_BUTTON_OUTLINED);
    ps_ui_compact_button(btn, 24);
    ps_ui_dense(btn);
    lv_obj_set_ext_click_area(btn, 10);
    lv_obj_add_event_cb(btn, tune_step, LV_EVENT_CLICKED, (void *)(intptr_t)code);
}

static lv_obj_t *card_base(lv_obj_t *parent, int32_t width_pct) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(width_pct), 50);
    ps_ui_pad(card.card, m3e_space(1), 2, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    return card.card;
}

static lv_obj_t *step_card(lv_obj_t *parent, const char *title, lv_subject_t *subject,
                           const char *fmt, int32_t down_code) {
    lv_obj_t *card = card_base(parent, 49);
    lv_obj_t *head = ps_ui_label(card, title, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(head);
    lv_obj_t *row = ps_ui_row(card);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    step_button(row, "-", down_code);
    lv_obj_t *value = ps_ui_label(row, "", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_label_bind_text(value, subject, fmt);
    ps_ui_text_center(value);
    lv_obj_set_width(value, 52);
    step_button(row, "+", down_code + 1);
    return card;
}

static lv_obj_t *readonly_card(lv_obj_t *parent, const char *title, const char *value,
                               const char *note) {
    lv_obj_t *card = card_base(parent, 49);
    lv_obj_t *head = ps_ui_label(card, title, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(head);
    lv_obj_t *row = ps_ui_row(card);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_label(row, value, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_label(row, note, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    return card;
}

static float toolhead_target(void) {
    const ps_ui_model *model = ps_ui_model_get();
    float target =
        model && model->snap.hotend.target_c > 0.0f ? model->snap.hotend.target_c : 210.0f;
    if (target < PS_INTENT_MIN_EXTRUDE_C)
        target = PS_INTENT_MIN_EXTRUDE_C;
    if (target > PS_INTENT_MAX_TOOLHEAD_C)
        target = PS_INTENT_MAX_TOOLHEAD_C;
    return target;
}

static void mpc_pressed(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    (void)e;
    if (model != NULL && model->firmware == PS_FIRMWARE_KALICO)
        (void)ps_ui_intent_submit(ps_intent_mpc_calibrate(PS_HEATER_TOOLHEAD, toolhead_target()));
    else
        (void)ps_ui_intent_submit(ps_intent_pid_calibrate(PS_HEATER_TOOLHEAD, toolhead_target()));
}

static lv_obj_t *mpc_card(lv_obj_t *parent, bool kalico) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_ELEVATED);
    lv_obj_set_size(card.card, LV_PCT(100), 52);
    ps_ui_pad(card.card, m3e_space(1), 0, 0);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *col = ps_ui_col(card.body);
    lv_obj_set_flex_grow(col, 1);
    ps_ui_label(col, kalico ? "Kalico MPC feedforward" : "PID filament preset", M3E_TEXT_LABEL,
                M3E_ROLE_ON_SURFACE);
    ps_ui_caption(col, kalico ? "Toolhead MPC • target from snapshot" : "Classic PID tuning",
                  M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *button = m3e_button_create(card.body, kalico ? "MPC" : "PID", M3E_BUTTON_TONAL);
    lv_obj_set_size(button, 62, 30);
    ps_ui_dense(button);
    lv_obj_add_event_cb(button, mpc_pressed, LV_EVENT_CLICKED, NULL);
    return card.card;
}

lv_obj_t *ps_console_tune_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = lv_obj_create(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(pane, true);
    lv_obj_set_scroll_dir(pane, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(pane, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(pane, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    ps_ui_transparent(pane);
    ps_ui_pad(pane, 0, m3e_space(1), 0);

    (void)step_card(pane, "Speed factor", ps_subj_speed, "%d%%", 0);
    (void)step_card(pane, "Flow rate", ps_subj_flow, "%d%%", 2);
    (void)readonly_card(pane, "Pressure advance", "--", "no telemetry");
    (void)step_card(pane, "Z-offset (mm)", ps_subj_zoffset, "%s", 4);
    (void)readonly_card(pane, "Max accel", "--", "no telemetry");
    (void)readonly_card(pane, "Max velocity", "--", "no telemetry");
    (void)mpc_card(pane, ctx->guard.firmware == PS_FIRMWARE_KALICO);
    return pane;
}
