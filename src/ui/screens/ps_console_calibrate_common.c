/*
 * Purpose: Shared Calibrate pane layout, confirmation dialog and action helpers.
 * Ownership: Creates children under caller parents; each dialog owns its pending intent.
 * Threading: Single UI thread only; confirm callback runs from LVGL event.
 * Lifetime: Widgets are LVGL-owned; pending intent is freed with its dialog.
 * Related: ui/screens/ps_console_calibrate_int.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include "config/ps_policy.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct calibrate_confirmation {
    ps_command_intent intent;
    uint64_t generation;
} calibrate_confirmation;

bool ps_calibrate_available(void) {
    const ps_ui_model *model = ps_ui_model_get();
    return model && ps_policy_allow_calibration() && model->control_enabled &&
           ps_ui_intent_control() && model->link_state == PS_LINK_LIVE && !model->link_stale &&
           !ps_print_state_is_active(model->snap.state);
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
    calibrate_confirmation *pending = user_data;
    if (!ps_calibrate_available() || ps_ui_model_get()->generation != pending->generation) {
        ps_ui_toast_show("Printer state changed. Review the calibration again.", 3200, true);
        return;
    }
    pending->intent.confirmed = true;
    (void)ps_ui_intent_submit(pending->intent);
}

void ps_calibrate_ask(const char *title, const char *message, const char *action,
                      ps_command_intent intent) {
    if (!ps_calibrate_available())
        return;
    calibrate_confirmation *pending = lv_malloc(sizeof(*pending));
    if (!pending)
        return;
    *pending = (calibrate_confirmation){intent, ps_ui_model_get()->generation};
    ps_ui_m3_confirm_dialog_owned(ps_ui_layer(), title, message, action, PS_UI_TR(back),
                                  confirm_submit, pending, lv_free);
}

void ps_calibrate_save_clicked(lv_event_t *e) {
    (void)e;
    ps_calibrate_ask("Save config?",
                     "Writes pending changes to printer.cfg and restarts the firmware.", "Save",
                     ps_intent_save_config());
}

lv_obj_t *ps_calibrate_scroll_col(lv_obj_t *parent) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(pane, true);
    lv_obj_set_scroll_dir(pane, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(pane, ps_ui_m3_space(3), ps_ui_m3_space(1), 0);
    return pane;
}

lv_obj_t *ps_calibrate_action_button(lv_obj_t *parent, const char *label, lv_event_cb_t cb,
                                     void *data, ps_ui_m3_button_variant_t variant) {
    lv_obj_t *button = ps_ui_m3_button_create(parent, label, variant);
    lv_obj_set_width(button, 0);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, ps_ui_m3_scale_px(36));
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, ps_ui_m3_space(2));
    ps_calibrate_gate(button);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

lv_obj_t *ps_calibrate_info_card(lv_obj_t *parent, const char *caption, const char *value) {
    ps_card_parts card = ps_ui_card(parent, NULL, PS_UI_M3_CARD_OUTLINED);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(card.body, 0, ps_ui_m3_space(1), 0);
    lv_obj_t *cap =
        ps_ui_label(card.body, caption, PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(cap, &lv_font_montserrat_10);
    lv_label_set_long_mode(cap, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(cap, LV_PCT(100));
    lv_obj_t *val = ps_ui_label(card.body, value, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(val, &lv_font_montserrat_12);
    lv_label_set_long_mode(val, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(val, LV_PCT(100));
    return card.card;
}
