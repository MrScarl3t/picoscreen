/*
 * Purpose: Console Input Shaper pane with ADXL resonance controls and preview curve.
 * Ownership: Creates children under caller parent; no retained widget state.
 * Threading: Single UI thread; confirmations use shared ask helper.
 * Lifetime: Widgets are LVGL-owned until the Console screen is rebuilt.
 * Related: ui/screens/ps_console_calibrate_int.h, ps_console_calibrate_fft.c
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include <stdio.h>

#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_util.h"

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

static lv_obj_t *recommendation_box(lv_obj_t *parent, const char *caption, const char *value,
                                    m3e_role_t value_role) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_width(box, 0);
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    ps_ui_min_height(box, 48);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_pad(box, m3e_space(2), 0, 0);
    m3e_style_apply_fill(box, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(box, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(box, M3E_SHAPE_MD);
    lv_obj_t *cap = ps_ui_label(box, caption, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(cap, &lv_font_montserrat_10);
    lv_obj_t *val = ps_ui_label(box, value, M3E_TEXT_LABEL, value_role);
    ps_ui_text_font(val, &lv_font_montserrat_10);
    lv_label_set_long_mode(val, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(val, LV_PCT(100));
    return box;
}

lv_obj_t *ps_calibrate_shaper_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_calibrate_scroll_col(parent);
    ps_card_parts card = ps_ui_card(pane, NULL, M3E_CARD_OUTLINED);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_pad(card.card, m3e_space(1), m3e_space(1), m3e_space(1));
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(card.body, 0, m3e_space(1), 0);

    lv_obj_t *top = ps_ui_row(card.body);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(top, 0, 0, m3e_space(1));
    lv_obj_t *title =
        ps_ui_label(top, "ADXL345 Input Shaper Resonance", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(title, 0);
    lv_obj_set_flex_grow(title, 1);
    lv_obj_t *run = m3e_button_create(top, "Run Resonance Test", M3E_BUTTON_FILLED);
    ps_ui_dense(run);
    lv_obj_set_height(run, 32);
    ps_ui_text_font(lv_obj_get_child(run, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(run, 8);
    lv_obj_add_event_cb(run, shaper_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)'\0');

    lv_obj_t *axes = ps_ui_row(card.body);
    lv_obj_set_width(axes, LV_PCT(100));
    ps_ui_pad(axes, 0, 0, m3e_space(1));
    ps_calibrate_action_button(axes, "SHAPER_CALIBRATE X", shaper_pressed, (void *)(intptr_t)'X',
                               M3E_BUTTON_TONAL);
    ps_calibrate_action_button(axes, "SHAPER_CALIBRATE Y", shaper_pressed, (void *)(intptr_t)'Y',
                               M3E_BUTTON_TONAL);

    {
        const ps_ui_model *model = ctx->model;
        const ps_calibration *cal = model ? &model->cal : NULL;
        bool x_ok = cal != NULL && cal->shaper_x_valid;
        bool y_ok = cal != NULL && cal->shaper_y_valid;
        if (x_ok || y_ok) {
            lv_obj_t *recs = ps_ui_row(card.body);
            lv_obj_set_width(recs, LV_PCT(100));
            ps_ui_pad(recs, 0, 0, m3e_space(1));
            char text[48];
            if (x_ok) {
                snprintf(text, sizeof(text), "%.15s @ %.1f Hz", cal->shaper_type_x,
                         (double)cal->shaper_freq_x);
                recommendation_box(recs, "X-Axis Saved in printer.cfg", text, M3E_ROLE_PRIMARY);
            }
            if (y_ok) {
                snprintf(text, sizeof(text), "%.15s @ %.1f Hz", cal->shaper_type_y,
                         (double)cal->shaper_freq_y);
                recommendation_box(recs, "Y-Axis Saved in printer.cfg", text, M3E_ROLE_TERTIARY);
            }
        }
        if (!x_ok || !y_ok) {
            (void)ps_calibrate_suggestion_card(
                card.body, "Not calibrated in printer.cfg - tap to calibrate",
                "Calibrate Input Shaper", shaper_pressed, (void *)(intptr_t)'\0');
        }
    }

    if (ps_calibrate_shaper_graph_enabled()) {
        (void)ps_calibrate_fft_curve_create(card.body);
    } else {
        lv_obj_t *hidden = ps_ui_label(card.body, "FFT Spectrum Plot hidden in Dev settings",
                                       M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
        ps_ui_text_center(hidden);
        lv_obj_set_width(hidden, LV_PCT(100));
    }
    return pane;
}
