/*
 * Purpose: Console PID / MPC & Level pane composing heater cards and MPC options.
 * Ownership: Creates children under caller parent; tracks option-chip widget refs.
 * Threading: Single UI thread only; settings notify and intents from callbacks.
 * Lifetime: Widgets are LVGL-owned; static refs reset on pane build/delete.
 * Related: ui/screens/ps_console_calibrate_int.h, ps_console_calibrate_heaters.c
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include "config/ps_policy.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_ui_intent.h"
#include <stdio.h>

#include "ui/ps_ui_util.h"

static const int32_t BP_VALUES[4] = {0, 3, 5, 7};
static const char *const BP_LABELS[4] = {"0", "3", "5", "7"};
static lv_obj_t *s_bp_button[4];
static lv_obj_t *s_ambient_button;

static bool is_kalico(const ps_ui_model *model) {
    return model != NULL && model->firmware == PS_FIRMWARE_KALICO;
}

static void highlight_breakpoints(int32_t active) {
    for (int i = 0; i < 4; i++) {
        if (s_bp_button[i])
            m3e_button_set_checked(s_bp_button[i], BP_VALUES[i] == active);
    }
}

static void breakpoint_pressed(lv_event_t *e) {
    int32_t value = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (!ps_policy_setting_key_allowed("features.mpc_fan_breakpoints"))
        return;
    ps_ui_notify_setting(PS_UI_SETTING_MPC_FAN_BREAKPOINTS, value);
    const ps_ui_model *model = ps_ui_model_get();
    highlight_breakpoints(model != NULL ? model->mpc_fan_breakpoints : value);
}

static void ambient_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *model = ps_ui_model_get();
    if (!ps_policy_setting_key_allowed("features.mpc_ambient_sensor"))
        return;
    bool next = !(model != NULL && model->mpc_ambient_sensor);
    ps_ui_notify_setting(PS_UI_SETTING_MPC_AMBIENT_SENSOR, next ? 1 : 0);
    if (s_ambient_button) {
        m3e_button_set_label(s_ambient_button, next ? "Ambient Sensor: On" : "Ambient Sensor: Off");
        m3e_button_set_checked(s_ambient_button, next);
    }
}

static lv_obj_t *mpc_options_row(lv_obj_t *parent, const ps_ui_model *model) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, m3e_space(2), m3e_space(1), m3e_space(1));
    m3e_style_apply_fill(box, M3E_ROLE_SURFACE_CONTAINER);
    m3e_style_apply_outline(box, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(box, M3E_SHAPE_MD);

    lv_obj_t *left = ps_ui_row(box);
    ps_ui_pad(left, 0, 0, m3e_space(1));
    lv_obj_t *label =
        ps_ui_label(left, "MPC Fan Breakpoints", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
    for (int i = 0; i < 4; i++) {
        lv_obj_t *btn = m3e_button_create(left, BP_LABELS[i], M3E_BUTTON_OUTLINED);
        ps_ui_compact_button(btn, 32);
        ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(btn, 8);
        lv_obj_add_event_cb(btn, breakpoint_pressed, LV_EVENT_CLICKED,
                            (void *)(intptr_t)BP_VALUES[i]);
        s_bp_button[i] = btn;
    }
    bool ambient = model != NULL && model->mpc_ambient_sensor;
    int32_t active = model != NULL ? model->mpc_fan_breakpoints : 0;
    highlight_breakpoints(active);

    s_ambient_button = m3e_button_create(
        box, ambient ? "Ambient Sensor: On" : "Ambient Sensor: Off", M3E_BUTTON_OUTLINED);
    ps_ui_dense(s_ambient_button);
    lv_obj_set_height(s_ambient_button, 34);
    ps_ui_text_font(lv_obj_get_child(s_ambient_button, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(s_ambient_button, 7);
    m3e_button_set_checked(s_ambient_button, ambient);
    lv_obj_add_event_cb(s_ambient_button, ambient_pressed, LV_EVENT_CLICKED, NULL);
    return box;
}

static int32_t s_feed_tool;

static void feed_tool_selected(lv_event_t *event) {
    s_feed_tool = (int32_t)(intptr_t)lv_event_get_user_data(event);
    lv_obj_t *selected = lv_event_get_current_target(event);
    lv_obj_t *bar = lv_obj_get_parent(selected);
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); ++i) {
        lv_obj_t *button = lv_obj_get_child(bar, (int32_t)i);
        m3e_button_set_checked(button, button == selected);
    }
}

static void feed_pressed(lv_event_t *event) {
    if (!ps_calibrate_available())
        return;
    static const char *const capacities[] = {"1.80", "2.20", "2.40"};
    intptr_t preset = (intptr_t)lv_event_get_user_data(event);
    char heater[16] = "extruder";
    char line[80];
    if (s_feed_tool > 0 && s_feed_tool < 4)
        snprintf(heater, sizeof(heater), "extruder%d", (int)s_feed_tool);
    snprintf(line, sizeof(line), "MPC_SET HEATER=%s FILAMENT_HEAT_CAPACITY=%s", heater,
             capacities[preset]);
    (void)ps_ui_intent_submit(ps_intent_gcode(line));
}

static lv_obj_t *feedforward_card(lv_obj_t *parent, uint8_t tools) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_ELEVATED);
    lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_pad(card.card, m3e_space(2), m3e_space(1), 0);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t *title = ps_ui_label(card.body, PS_UI_TR(calibrate_feedforward), M3E_TEXT_LABEL,
                                  M3E_ROLE_ON_SURFACE);
    ps_ui_fit(title);
    lv_obj_t *caption =
        ps_ui_caption(card.body, PS_UI_TR(calibrate_feedforward_note), M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    s_feed_tool = 0;
    if (tools > 1) {
        const char *const labels[] = {"T0", "T1", "T2", "T3"};
        lv_obj_t *selector =
            ps_ui_segment(card.body, labels, tools > 4 ? 4u : tools, 0, feed_tool_selected);
        lv_obj_set_size(selector, LV_PCT(100), m3e_scale_px(32));
    }
    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, 4);
    const char *const labels[] = {"PLA (1.80)", "PETG (2.20)", "ABS/ASA (2.40)"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = m3e_button_create(row, labels[i], M3E_BUTTON_TONAL);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_height(btn, 32);
        ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(btn, 8);
        ps_calibrate_gate(btn);
        lv_obj_add_event_cb(btn, feed_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    return card.card;
}

static void pid_pane_deleted(lv_event_t *e) {
    (void)e;
    for (int i = 0; i < 4; i++)
        s_bp_button[i] = NULL;
    s_ambient_button = NULL;
}

lv_obj_t *ps_calibrate_pid_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    ps_calibrate_heaters_begin(model);
    for (int i = 0; i < 4; i++)
        s_bp_button[i] = NULL;
    s_ambient_button = NULL;

    lv_obj_t *pane = ps_calibrate_scroll_col(parent);
    for (int i = 0; i < 3; i++) {
        ps_heater_target target = (ps_heater_target)i;
        if (ps_calibrate_heater_available(model, target))
            (void)ps_calibrate_heater_card(pane, target, model);
    }
    if (is_kalico(model)) {
        (void)mpc_options_row(pane, model);
        if (model->caps.flags & PS_CAP_MPC)
            (void)feedforward_card(pane, model->toolheads);
    }
    (void)ps_calibrate_tune_all_card(pane, model);

    lv_obj_t *save_row = ps_ui_row(pane);
    lv_obj_set_width(save_row, LV_PCT(100));
    ps_calibrate_action_button(save_row, "SAVE_CONFIG", ps_calibrate_save_clicked, NULL,
                               M3E_BUTTON_OUTLINED);
    lv_obj_add_event_cb(pane, pid_pane_deleted, LV_EVENT_DELETE, NULL);
    return pane;
}
