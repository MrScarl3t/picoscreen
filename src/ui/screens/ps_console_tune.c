/*
 * Purpose: Builds the Console "Tune" pane with live speed, flow, Z-offset, PA, limits and MPC
 * cards. Ownership: Widgets are created under the Console pane parent owned by ps_console.c.
 * Threading: Single UI thread; intents are queued, never sent from here.
 * Lifetime: Widgets are LVGL-owned; the pane is destroyed with the Console screen.
 * Related: ui/screens/ps_console.c, core/ps_intent.h, ui/ps_ui_util.h
 */
#include <stdint.h>
#include <stdio.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

#define PA_STEP 0.01f
#define PA_MIN 0.0f
#define PA_MAX 2.0f
#define ACCEL_STEP 100.0f
#define ACCEL_MIN 100.0f
#define ACCEL_MAX 20000.0f
#define VELOCITY_STEP 10.0f
#define VELOCITY_MIN 10.0f
#define VELOCITY_MAX 1000.0f

static const char *const s_mpc_presets[3][2] = {
    {"PLA (1.80)", "MPC_SET HEATER=extruder FILAMENT_HEAT_CAPACITY=1.80"},
    {"PETG (2.20)", "MPC_SET HEATER=extruder FILAMENT_HEAT_CAPACITY=2.20"},
    {"ABS/ASA (2.40)", "MPC_SET HEATER=extruder FILAMENT_HEAT_CAPACITY=2.40"},
};

static float clampf(float value, float lo, float hi) {
    if (value < lo)
        return lo;
    if (value > hi)
        return hi;
    return value;
}

static uint8_t clamp_percent(int32_t value) {
    if (value < 1)
        return 1;
    if (value > (int32_t)PS_INTENT_MAX_PERCENT)
        return (uint8_t)PS_INTENT_MAX_PERCENT;
    return (uint8_t)value;
}

static bool mpc_available(const ps_ui_model *model) {
    return model != NULL && model->firmware == PS_FIRMWARE_KALICO &&
           (model->caps.flags & PS_CAP_MPC) != 0;
}

static void submit_gcode(const char *text) {
    (void)ps_ui_intent_submit(ps_intent_gcode(text));
}

static void tune_limit_step(int32_t code, const ps_ui_model *model) {
    char line[64];
    float value;
    if (code == 6 || code == 7) {
        value = model && model->snap.pressure_advance_valid ? model->snap.pressure_advance : 0.0f;
        value = clampf(value + (code == 7 ? PA_STEP : -PA_STEP), PA_MIN, PA_MAX);
        snprintf(line, sizeof(line), "SET_PRESSURE_ADVANCE ADVANCE=%.2f", value);
    } else if (code == 8 || code == 9) {
        value = model && model->snap.max_accel_valid ? model->snap.max_accel : 3000.0f;
        value = clampf(value + (code == 9 ? ACCEL_STEP : -ACCEL_STEP), ACCEL_MIN, ACCEL_MAX);
        snprintf(line, sizeof(line), "SET_VELOCITY_LIMIT ACCEL=%.0f", value);
    } else {
        value = model && model->snap.max_velocity_valid ? model->snap.max_velocity : 300.0f;
        value = clampf(value + (code == 11 ? VELOCITY_STEP : -VELOCITY_STEP), VELOCITY_MIN,
                       VELOCITY_MAX);
        snprintf(line, sizeof(line), "SET_VELOCITY_LIMIT VELOCITY=%.1f", value);
    }
    submit_gcode(line);
}

static void tune_step(lv_event_t *e) {
    int32_t code = (int32_t)(intptr_t)lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    int32_t speed = lv_subject_get_int(ps_subj_speed);
    int32_t flow = lv_subject_get_int(ps_subj_flow);
    if (code >= 6) {
        tune_limit_step(code, model);
        return;
    }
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
    ps_ui_compact_button(btn, 32);
    ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_12);
    lv_obj_set_ext_click_area(btn, 8);
    lv_obj_add_event_cb(btn, tune_step, LV_EVENT_CLICKED, (void *)(intptr_t)code);
}

static lv_obj_t *card_base(lv_obj_t *parent, int32_t width_pct) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(width_pct), LV_SIZE_CONTENT);
    ps_ui_min_height(card.card, 62);
    ps_ui_pad(card.card, m3e_space(1), m3e_space(1), m3e_space(1));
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
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    step_button(row, "-", down_code);
    lv_obj_t *value = ps_ui_label(row, "", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_label_bind_text(value, subject, fmt);
    ps_ui_text_center(value);
    lv_obj_set_width(value, 58);
    step_button(row, "+", down_code + 1);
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
    if (!ps_policy_allow_calibration())
        return;
    if (mpc_available(model))
        (void)ps_ui_intent_submit(ps_intent_mpc_calibrate(PS_HEATER_TOOLHEAD, toolhead_target()));
    else
        (void)ps_ui_intent_submit(ps_intent_pid_calibrate(PS_HEATER_TOOLHEAD, toolhead_target()));
}

static void feed_pressed(lv_event_t *e) {
    const char *command = lv_event_get_user_data(e);
    if (command)
        submit_gcode(command);
}

static lv_obj_t *mpc_card(lv_obj_t *parent, bool mpc) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_ELEVATED);
    lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_min_height(card.card, 58);
    ps_ui_pad(card.card, m3e_space(1), 0, 0);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *col = ps_ui_col(card.body);
    lv_obj_set_flex_grow(col, 1);
    ps_ui_label(col, "Toolhead calibration", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_caption(col,
                  mpc ? "MPC calibrate - target from snapshot" : "PID calibrate - classic tuning",
                  M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *button = m3e_button_create(card.body, mpc ? "MPC" : "PID", M3E_BUTTON_TONAL);
    lv_obj_set_size(button, 62, 32);
    ps_ui_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_12);
    lv_obj_set_ext_click_area(button, 8);
    lv_obj_add_event_cb(button, mpc_pressed, LV_EVENT_CLICKED, NULL);
    return card.card;
}

static lv_obj_t *feedforward_card(lv_obj_t *parent) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_ELEVATED);
    lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_pad(card.card, m3e_space(1), 2, 0);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t *title = ps_ui_label(card.body, "Kalico MPC filament feedforward", M3E_TEXT_LABEL,
                                  M3E_ROLE_ON_SURFACE);
    ps_ui_fit(title);
    lv_obj_t *caption = ps_ui_caption(card.body, "Sets FILAMENT_HEAT_CAPACITY on extruder",
                                      M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, 4);
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = m3e_button_create(row, s_mpc_presets[i][0], M3E_BUTTON_TONAL);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_height(btn, 32);
        ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(btn, 8);
        lv_obj_add_event_cb(btn, feed_pressed, LV_EVENT_CLICKED, (void *)s_mpc_presets[i][1]);
    }
    return card.card;
}

lv_obj_t *ps_console_tune_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ps_ui_model_get();
    bool mpc = mpc_available(model);
    lv_obj_t *pane = lv_obj_create(parent);
    (void)ctx;
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(pane, true);
    lv_obj_set_scroll_dir(pane, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(pane, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(pane, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    ps_ui_transparent(pane);
    ps_ui_pad(pane, 0, m3e_space(1), m3e_space(1));

    (void)step_card(pane, "Speed factor", ps_subj_speed, "%d%%", 0);
    (void)step_card(pane, "Flow rate", ps_subj_flow, "%d%%", 2);
    (void)step_card(pane, "Pressure advance", ps_subj_pa, "%s", 6);
    (void)step_card(pane, "Z-offset (mm)", ps_subj_zoffset, "%s", 4);
    (void)step_card(pane, "Max accel", ps_subj_accel, "%s", 8);
    (void)step_card(pane, "Max velocity", ps_subj_velocity, "%s", 10);
    if (ps_policy_allow_calibration()) {
        (void)mpc_card(pane, mpc);
        if (mpc)
            (void)feedforward_card(pane);
    }
    return pane;
}
