/*
 * Purpose: Console Input Shaper pane with resonance controls and saved shaper values.
 * Ownership: Creates children under caller parent; no retained widget state.
 * Threading: Single UI thread; confirmations use shared ask helper.
 * Lifetime: Widgets are LVGL-owned until the Console screen is rebuilt.
 * Related: ui/screens/ps_console_calibrate_int.h, ps_console_calibrate_common.c
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include <stdio.h>

#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

static void shaper_pressed(lv_event_t *e) {
    char axis = (char)(intptr_t)lv_event_get_user_data(e);
    if (axis == '\0') {
        ps_calibrate_ask("Input shaper?",
                         "Runs SHAPER_CALIBRATE on both axes; the toolhead will move.", "Calibrate",
                         ps_intent_input_shaper('\0'));
    } else {
        ps_calibrate_ask("Input shaper?",
                         "Runs SHAPER_CALIBRATE on this axis; the toolhead will move.", "Calibrate",
                         ps_intent_input_shaper(axis));
    }
}

lv_obj_t *ps_calibrate_shaper_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    const ps_calibration *cal = model ? &model->cal : NULL;
    lv_obj_t *pane = ps_calibrate_scroll_col(parent);
    if (model && (model->caps.flags & PS_CAP_RESONANCE_TESTER)) {
        lv_obj_t *both = ps_ui_row(pane);
        lv_obj_set_width(both, LV_PCT(100));
        ps_calibrate_action_button(both, "Run Resonance Test", shaper_pressed, NULL,
                                   PS_UI_M3_BUTTON_FILLED);
        lv_obj_t *axes = ps_ui_row(pane);
        lv_obj_set_width(axes, LV_PCT(100));
        ps_ui_pad(axes, 0, 0, ps_ui_m3_space(1));
        ps_calibrate_action_button(axes, "Calibrate X", shaper_pressed, (void *)(intptr_t)'X',
                                   PS_UI_M3_BUTTON_TONAL);
        ps_calibrate_action_button(axes, "Calibrate Y", shaper_pressed, (void *)(intptr_t)'Y',
                                   PS_UI_M3_BUTTON_TONAL);
        (void)ps_calibrate_info_card(pane, "Resonance results",
                                     "View recommendations in Terminal, then save config.");
        lv_obj_t *save = ps_ui_row(pane);
        lv_obj_set_width(save, LV_PCT(100));
        ps_calibrate_action_button(save, "SAVE_CONFIG", ps_calibrate_save_clicked, NULL,
                                   PS_UI_M3_BUTTON_OUTLINED);
    } else {
        (void)ps_calibrate_info_card(pane, "Resonance test unavailable",
                                     "A configured resonance_tester is required.");
    }

    if (!cal || !cal->shaper_x_valid || !cal->shaper_y_valid)
        (void)ps_calibrate_info_card(pane, "Saved input shaper", "Not calibrated in printer.cfg");
    if (cal && cal->shaper_x_valid) {
        char text[48];
        snprintf(text, sizeof(text), "%.15s @ %.1f Hz", cal->shaper_type_x,
                 (double)cal->shaper_freq_x);
        (void)ps_calibrate_info_card(pane, "X axis in printer.cfg", text);
    }
    if (cal && cal->shaper_y_valid) {
        char text[48];
        snprintf(text, sizeof(text), "%.15s @ %.1f Hz", cal->shaper_type_y,
                 (double)cal->shaper_freq_y);
        (void)ps_calibrate_info_card(pane, "Y axis in printer.cfg", text);
    }
    return pane;
}
