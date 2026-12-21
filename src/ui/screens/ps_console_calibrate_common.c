/*
 * Purpose: Shared Calibrate pane layout, confirmation dialog and action helpers.
 * Ownership: Creates children under caller parents; one static pending intent.
 * Threading: Single UI thread only; confirm callback runs from LVGL event.
 * Lifetime: Widgets are LVGL-owned; pending intent is copied by value.
 * Related: ui/screens/ps_console_calibrate_int.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include "config/ps_policy.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static ps_command_intent s_pending;

bool ps_calibrate_available(void) {
    const ps_ui_model *model = ps_ui_model_get();
    return ps_policy_allow_calibration() && ps_ui_intent_control() &&
           model->link_state == PS_LINK_LIVE && !ps_print_state_is_active(model->snap.state);
}

static void refresh_gate(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *button = lv_observer_get_target(observer);
    lv_obj_set_state(button, LV_STATE_DISABLED, !ps_calibrate_available());
}

void ps_calibrate_gate(lv_obj_t *button) {
    lv_subject_add_observer_obj(ps_subj_state, refresh_gate, button, NULL);
    lv_subject_add_observer_obj(ps_subj_link, refresh_gate, button, NULL);
}

static void confirm_submit(void *user_data) {
    (void)user_data;
    if (!ps_calibrate_available())
        return;
    s_pending.confirmed = true;
    (void)ps_ui_intent_submit(s_pending);
}

void ps_calibrate_ask(const char *title, const char *message, const char *action,
                      ps_command_intent intent) {
    if (!ps_policy_allow_calibration())
        return;
    s_pending = intent;
    m3e_confirm_dialog(ps_ui_layer(), title, message, action, "Back", confirm_submit, NULL);
}

void ps_calibrate_save_clicked(lv_event_t *e) {
    (void)e;
    ps_calibrate_ask("Save config?", "Writes printer config; a firmware restart is required.",
                     "Save", ps_intent_save_config());
}

lv_obj_t *ps_calibrate_scroll_col(lv_obj_t *parent) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(pane, true);
    lv_obj_set_scroll_dir(pane, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(pane, m3e_space(3), m3e_space(1), 0);
    return pane;
}

lv_obj_t *ps_calibrate_action_button(lv_obj_t *parent, const char *label, lv_event_cb_t cb,
                                     void *data, m3e_button_variant_t variant) {
    lv_obj_t *button = m3e_button_create(parent, label, variant);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 34);
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, 7);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

lv_obj_t *ps_calibrate_suggestion_card(lv_obj_t *parent, const char *message,
                                       const char *action_label, lv_event_cb_t cb, void *data) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_OUTLINED);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_pad(card.card, m3e_space(2), m3e_space(1), m3e_space(1));
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(card.body, 0, m3e_space(1), 0);
    lv_obj_t *label = ps_ui_label(card.body, message, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(label, &lv_font_montserrat_12);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, LV_PCT(100));
    if (action_label != NULL && cb != NULL) {
        lv_obj_t *row = ps_ui_row(card.body);
        lv_obj_set_width(row, LV_PCT(100));
        ps_ui_pad(row, 0, 0, 0);
        ps_calibrate_gate(
            ps_calibrate_action_button(row, action_label, cb, data, M3E_BUTTON_TONAL));
    }
    return card.card;
}

lv_obj_t *ps_calibrate_info_card(lv_obj_t *parent, const char *caption, const char *value) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_OUTLINED);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_pad(card.card, m3e_space(2), m3e_space(1), m3e_space(1));
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(card.body, 0, m3e_space(1), 0);
    lv_obj_t *cap = ps_ui_label(card.body, caption, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(cap, &lv_font_montserrat_10);
    lv_label_set_long_mode(cap, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(cap, LV_PCT(100));
    lv_obj_t *val = ps_ui_label(card.body, value, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(val, &lv_font_montserrat_12);
    lv_label_set_long_mode(val, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(val, LV_PCT(100));
    return card.card;
}
