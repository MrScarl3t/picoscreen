/*
 * Purpose: Sequential heater tune-all card, review modal and intent builder.
 * Ownership: Creates children under caller parent; modal is LVGL-owned.
 * Threading: Single UI thread only; start callback submits a confirmed intent.
 * Lifetime: Widgets are LVGL-owned; state read from heater-card module.
 * Related: ui/screens/ps_console_calibrate_int.h, ps_console_calibrate_heaters.c
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>
#include <string.h>

#include "ui/ps_ui_util.h"

_Static_assert(PS_INTENT_MAX_TUNE_JOBS >= 3, "All heater types must fit in the review");

static const char *const HEATER_LABELS[3] = {"Toolhead", "Heated Bed", "Chamber"};

static void tune_all_open(lv_event_t *e) {
    (void)e;
    if (!ps_calibrate_available())
        return;
    const ps_ui_model *model = ps_ui_model_get();
    ps_command_intent intent = ps_intent_tune_all_heaters();
    char review[256] = "Heaters tune one at a time. Use Save Config after tuning completes.";
    size_t used = strlen(review);
    for (int i = 0; i < 3; i++) {
        ps_heater_target target = (ps_heater_target)i;
        if (!ps_calibrate_heater_available(model, target))
            continue;
        ps_tune_job *job = &intent.data.tune_all.jobs[intent.data.tune_all.count++];
        job->target = target;
        job->target_c = (float)ps_calibrate_heater_target_value(target);
        job->mpc = ps_calibrate_heater_use_mpc(model, target);
        int written = snprintf(review + used, sizeof(review) - used, "\n%s: %s %d °C",
                               HEATER_LABELS[i], job->mpc ? "MPC" : "PID", (int)job->target_c);
        if (written < 0 || (size_t)written >= sizeof(review) - used)
            return;
        used += (size_t)written;
    }
    if (intent.data.tune_all.count)
        ps_calibrate_ask("Tune all heaters", review, "Start sequential tuning", intent);
}

lv_obj_t *ps_calibrate_tune_all_card(lv_obj_t *parent) {
    ps_card_parts card = ps_ui_card(parent, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *info = ps_ui_col(card.body);
    lv_obj_set_width(info, 0);
    lv_obj_set_flex_grow(info, 1);
    ps_ui_pad(info, 0, 0, 0);
    lv_obj_t *title =
        ps_ui_label(info, "Tune all heaters", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    lv_obj_t *copy = ps_ui_label(info, "Sequential • review targets first", PS_UI_M3_TEXT_MICRO,
                                 PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(copy, &lv_font_montserrat_10);
    lv_obj_t *button = ps_ui_m3_button_create(card.body, "Tune all", PS_UI_M3_BUTTON_FILLED);
    ps_ui_dense(button);
    lv_obj_set_height(button, 34);
    lv_obj_set_ext_click_area(button, 7);
    ps_calibrate_gate(button);
    lv_obj_add_event_cb(button, tune_all_open, LV_EVENT_CLICKED, NULL);
    return card.card;
}
