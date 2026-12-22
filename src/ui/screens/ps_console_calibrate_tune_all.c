/*
 * Purpose: Sequential heater tune-all card, review modal and intent builder.
 * Ownership: Creates children under caller parent; modal is LVGL-owned.
 * Threading: Single UI thread only; start callback submits a confirmed intent.
 * Lifetime: Widgets are LVGL-owned; state read from heater-card module.
 * Related: ui/screens/ps_console_calibrate_int.h, ps_console_calibrate_heaters.c
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include <stdio.h>

#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static const char *const HEATER_LABELS[3] = {"Toolhead", "Heated Bed", "Chamber"};

static void tune_all_start(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    ps_command_intent intent = ps_intent_tune_all_heaters();
    uint8_t count = 0;
    for (int i = 0; i < 3; i++) {
        ps_heater_target target = (ps_heater_target)i;
        if (!ps_calibrate_heater_available(model, target) || count >= PS_INTENT_MAX_TUNE_JOBS)
            continue;
        ps_tune_job *job = &intent.data.tune_all.jobs[count++];
        job->target = target;
        job->target_c = (float)ps_calibrate_heater_target_value(target);
        job->mpc = ps_calibrate_heater_use_mpc(model, target);
    }
    intent.data.tune_all.count = count;
    if (dialog)
        m3e_modal_close(dialog);
    if (count == 0)
        return;
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void tune_all_cancel(lv_event_t *e) {
    lv_obj_t *dialog = lv_event_get_user_data(e);
    if (dialog)
        m3e_modal_close(dialog);
}

static void tune_all_open(lv_event_t *e) {
    (void)e;
    const ps_ui_model *model = ps_ui_model_get();
    lv_obj_t *dialog = m3e_modal_create(ps_ui_layer(), "Tune all heaters");
    if (!dialog)
        return;
    m3e_modal_set_compact(dialog, m3e_tokens_compact());
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_t *help = ps_ui_label(
        body,
        "Review the individual PID/MPC settings first. Selected heaters run one at a time in the "
        "order shown. Results are simulated, not written to firmware.",
        M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(help, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(help, LV_PCT(100));
    for (int i = 0; i < 3; i++) {
        ps_heater_target target = (ps_heater_target)i;
        if (!ps_calibrate_heater_available(model, target))
            continue;
        char line[80];
        snprintf(line, sizeof(line), "%s • %s • %d°C", HEATER_LABELS[i],
                 ps_calibrate_heater_use_mpc(model, target) ? "MPC" : "PID",
                 (int)ps_calibrate_heater_target_value(target));
        lv_obj_t *row = ps_ui_surface_box(body, 28, M3E_ROLE_SURFACE_LOW, true);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_t *label = ps_ui_label(row, line, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
        ps_ui_text_font(label, &lv_font_montserrat_12);
    }
    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel = m3e_button_create(footer, PS_UI_TR(cancel), M3E_BUTTON_TEXT);
    ps_ui_dense(cancel);
    lv_obj_set_height(cancel, 34);
    lv_obj_set_ext_click_area(cancel, 7);
    lv_obj_add_event_cb(cancel, tune_all_cancel, LV_EVENT_CLICKED, dialog);
    lv_obj_t *start = m3e_button_create(footer, "Start sequential tuning", M3E_BUTTON_FILLED);
    ps_ui_dense(start);
    lv_obj_set_height(start, 34);
    ps_ui_text_font(lv_obj_get_child(start, 0), &lv_font_montserrat_10);
    lv_obj_set_ext_click_area(start, 7);
    lv_obj_add_event_cb(start, tune_all_start, LV_EVENT_CLICKED, dialog);
}

lv_obj_t *ps_calibrate_tune_all_card(lv_obj_t *parent, const ps_ui_model *model) {
    (void)model;
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 0, m3e_space(1));
    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_width(info, 0);
    lv_obj_set_flex_grow(info, 1);
    ps_ui_pad(info, 0, 0, 0);
    lv_obj_t *title = ps_ui_label(info, "Tune all heaters", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    lv_obj_t *copy = ps_ui_label(info, "Sequential • review targets first", M3E_TEXT_MICRO,
                                 M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(copy, &lv_font_montserrat_10);
    lv_obj_t *button = m3e_button_create(card.body, "Tune all", M3E_BUTTON_FILLED);
    ps_ui_dense(button);
    lv_obj_set_height(button, 34);
    lv_obj_set_ext_click_area(button, 7);
    lv_obj_add_event_cb(button, tune_all_open, LV_EVENT_CLICKED, NULL);
    return card.card;
}
