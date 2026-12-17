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
    if (is_kalico(model))
        (void)mpc_options_row(pane, model);
    (void)ps_calibrate_tune_all_card(pane, model);

    lv_obj_t *save_row = ps_ui_row(pane);
    lv_obj_set_width(save_row, LV_PCT(100));
    ps_calibrate_action_button(save_row, "SAVE_CONFIG", ps_calibrate_save_clicked, NULL,
                               M3E_BUTTON_OUTLINED);
    lv_obj_add_event_cb(pane, pid_pane_deleted, LV_EVENT_DELETE, NULL);
    return pane;
}
