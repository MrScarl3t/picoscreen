/*
 * Purpose: Console PID / MPC & Level pane composing heater cards and MPC feedforward.
 * Ownership: Creates children under caller parent; tracks the selected feedforward tool.
 * Threading: Single UI thread only; settings notify and intents from callbacks.
 * Lifetime: Widgets are LVGL-owned; static refs reset on pane build/delete.
 * Related: ui/screens/ps_console_calibrate_int.h, ps_console_calibrate_heaters.c
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include "ui/ps_ui_intent.h"
#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>

#include "ui/ps_ui_util.h"

static int32_t s_feed_tool;

static void feed_tool_selected(lv_event_t *event) {
    uint8_t tool = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    if (!ps_intent_preheat_tool_available(&ps_ui_model_get()->caps, tool))
        return;
    uint32_t previous = (uint32_t)s_feed_tool;
    s_feed_tool = tool;
    lv_obj_t *selected = lv_event_get_current_target(event);
    lv_obj_t *bar = lv_obj_get_parent(selected);
    ps_ui_segment_select(bar, previous, tool);
}

static void feed_pressed(lv_event_t *event) {
    const ps_ui_model *model = ps_ui_model_get();
    if (!ps_calibrate_available() || model->firmware != PS_FIRMWARE_KALICO ||
        !(model->caps.flags & PS_CAP_MPC) || s_feed_tool < 0 ||
        !ps_intent_preheat_tool_available(&model->caps, (uint8_t)s_feed_tool))
        return;
    static const char *const capacities[] = {"1.80", "2.20", "2.40"};
    intptr_t preset = (intptr_t)lv_event_get_user_data(event);
    if (preset < 0 || preset >= (intptr_t)(sizeof(capacities) / sizeof(capacities[0])))
        return;
    const char *heater = ps_intent_preheat_heater((uint8_t)s_feed_tool);
    char line[128];
    int written = snprintf(line, sizeof(line), "MPC_SET HEATER=%s FILAMENT_HEAT_CAPACITY=%s",
                           heater, capacities[preset]);
    if (written < 0 || (size_t)written >= sizeof(line))
        return;
    size_t used = (size_t)written;
    if (model->mpc_fan_breakpoints > 0) {
        written = snprintf(line + used, sizeof(line) - used, " FAN_BREAKPOINTS=%d",
                           (int)model->mpc_fan_breakpoints);
        if (written < 0 || (size_t)written >= sizeof(line) - used)
            return;
        used += (size_t)written;
    }
    if (model->mpc_ambient_sensor) {
        written = snprintf(line + used, sizeof(line) - used, " AMBIENT_SENSOR=1");
        if (written < 0 || (size_t)written >= sizeof(line) - used)
            return;
    }
    (void)ps_ui_intent_submit(ps_intent_gcode(line));
}

static lv_obj_t *feedforward_card(lv_obj_t *parent, const ps_ui_model *model) {
    ps_card_parts card = ps_ui_card(parent, NULL, PS_UI_M3_CARD_ELEVATED);
    lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t *title = ps_ui_label(card.body, PS_UI_TR(calibrate_feedforward), PS_UI_M3_TEXT_LABEL,
                                  PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_fit(title);
    lv_obj_t *caption = ps_ui_caption(card.body, PS_UI_TR(calibrate_feedforward_note),
                                      PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    s_feed_tool = 0;
    if (model->toolheads > 1) {
        const char *const labels[] = {"T0", "T1", "T2", "T3"};
        lv_obj_t *selector =
            ps_ui_segment(card.body, labels, LV_MIN(model->toolheads, PS_PREHEAT_TOOL_COUNT), 0,
                          feed_tool_selected);
        lv_obj_set_size(selector, LV_PCT(100), ps_ui_m3_scale_px(32));
        for (uint8_t i = 0; i < lv_obj_get_child_count(selector); i++) {
            lv_obj_set_state(lv_obj_get_child(selector, i), LV_STATE_DISABLED,
                             !ps_intent_preheat_tool_available(&model->caps, i));
        }
    }
    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(1));
    const char *const labels[] = {"PLA (1.80)", "PETG (2.20)", "ABS/ASA (2.40)"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = ps_ui_m3_button_create(row, labels[i], PS_UI_M3_BUTTON_TONAL);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_height(btn, 32);
        ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(btn, 8);
        ps_calibrate_gate(btn);
        lv_obj_add_event_cb(btn, feed_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    return card.card;
}

lv_obj_t *ps_calibrate_pid_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    ps_calibrate_heaters_begin(model);
    lv_obj_t *pane = ps_calibrate_scroll_col(parent);
    bool any_heater = false;
    for (int i = 0; i < 3; i++) {
        ps_heater_target target = (ps_heater_target)i;
        if (ps_calibrate_heater_available(model, target)) {
            (void)ps_calibrate_heater_card(pane, target, model);
            any_heater = true;
        }
    }
    if (!any_heater) {
        (void)ps_calibrate_info_card(pane, PS_UI_TR(heater_tuning_unavailable),
                                     PS_UI_TR(no_heaters_reported));
        return pane;
    }
    if (model->firmware == PS_FIRMWARE_KALICO && (model->caps.flags & PS_CAP_MPC) &&
        ps_intent_preheat_tool_available(&model->caps, 0))
        (void)feedforward_card(pane, model);
    (void)ps_calibrate_tune_all_card(pane);

    lv_obj_t *save_row = ps_ui_row(pane);
    lv_obj_set_width(save_row, LV_PCT(100));
    ps_calibrate_action_button(save_row, "SAVE_CONFIG", ps_calibrate_save_clicked, NULL,
                               PS_UI_M3_BUTTON_OUTLINED);
    return pane;
}
