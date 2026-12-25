/*
 * Purpose: Console Probe & Sheets pane with probe, screws tilt and sheet offsets.
 * Ownership: Creates children under caller parent; tracks four sheet row widgets.
 * Threading: Single UI thread only; clicks persist settings and submit intents.
 * Lifetime: Widgets are LVGL-owned; static widget refs reset on rebuild/delete.
 * Related: ui/screens/ps_console_calibrate_int.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

static const char *const SHEET_NAMES[4] = {"Textured PEI", "Smooth PEI", "CryoGrip", "G10"};
static lv_obj_t *s_sheet_box[4];

static int32_t clamp_sheet_index(int32_t index) {
    if (index < 0)
        return 0;
    if (index > 3)
        return 3;
    return index;
}

static bool sheet_apply_allowed(const ps_ui_model *model) {
    return model != NULL && (model->caps.flags & PS_CAP_GCODE_MOVE) &&
           ps_policy_setting_key_allowed("features.active_sheet");
}

static bool model_can_probe(const ps_ui_model *model) {
    return model != NULL && (model->caps.flags & PS_CAP_PROBE);
}

static bool model_can_level(const ps_ui_model *model) {
    return model != NULL && (model->caps.flags & PS_CAP_SCREWS_TILT) &&
           (model->firmware == PS_FIRMWARE_KLIPPER || model->firmware == PS_FIRMWARE_KALICO);
}

static void sheet_gate(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *button = lv_observer_get_target_obj(observer);
    lv_obj_set_state(button, LV_STATE_DISABLED,
                     !ps_calibrate_available() || !sheet_apply_allowed(ps_ui_model_get()));
}

static void sheet_bind_gate(lv_obj_t *button) {
    lv_subject_add_observer_obj(ps_subj_state, sheet_gate, button, NULL);
    lv_subject_add_observer_obj(ps_subj_link, sheet_gate, button, NULL);
}

static void highlight_sheets(int32_t active) {
    for (int i = 0; i < 4; i++) {
        if (s_sheet_box[i])
            ps_ui_m3_button_set_checked(s_sheet_box[i], i == active);
    }
}

static void sheet_pressed(lv_event_t *e) {
    int32_t index = clamp_sheet_index((int32_t)(intptr_t)lv_event_get_user_data(e));
    const ps_ui_model *model = ps_ui_model_get();
    if (!ps_calibrate_available() || !sheet_apply_allowed(model))
        return;
    float offset_mm = (float)model->sheet_offsets_milli[index] / 1000.0f;
    if (ps_ui_intent_submit(ps_intent_zoffset_abs(offset_mm)) != PS_OK)
        return;
    ps_ui_notify_setting(PS_UI_SETTING_ACTIVE_SHEET, index);
    highlight_sheets(index);
    char text[64];
    snprintf(text, sizeof(text), PS_UI_TR(sheet_toast_format), SHEET_NAMES[index]);
    ps_ui_toast_show(text, 2200, false);
}

static void probe_pressed(lv_event_t *e) {
    (void)e;
    if (!model_can_probe(ps_ui_model_get()))
        return;
    ps_calibrate_ask(PS_UI_TR(probe_calibrate_confirm), PS_UI_TR(probe_calibrate_body),
                     PS_UI_TR(probe), ps_intent_probe_calibrate());
}

static void screws_pressed(lv_event_t *e) {
    (void)e;
    if (!model_can_level(ps_ui_model_get()))
        return;
    ps_calibrate_ask(PS_UI_TR(screws_tilt_confirm), PS_UI_TR(screws_tilt_body), PS_UI_TR(confirm),
                     ps_intent_screws_tilt_calculate());
}

static lv_obj_t *sheet_box_create(lv_obj_t *group, int32_t index, const ps_ui_model *model,
                                  bool active) {
    int32_t milli = model != NULL ? model->sheet_offsets_milli[index] : 0;
    char label[64];
    snprintf(label, sizeof(label), "%s  %+.3f mm", SHEET_NAMES[index], (double)milli / 1000.0);
    lv_obj_t *button = ps_ui_m3_button_create(group, label, PS_UI_M3_BUTTON_OUTLINED);
    if (!button)
        return NULL;
    lv_obj_set_width(button, LV_PCT(48));
    lv_obj_set_height(button, ps_ui_m3_scale_px(48));
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text) {
        ps_ui_text_font(text, &lv_font_montserrat_12);
        lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
        lv_obj_set_width(text, LV_PCT(100));
        ps_ui_text_center(text);
    }
    ps_ui_m3_button_group_add(group, button);
    ps_ui_m3_button_set_checked(button, active);
    sheet_bind_gate(button);
    lv_obj_set_state(button, LV_STATE_DISABLED,
                     !ps_calibrate_available() || !sheet_apply_allowed(model));
    lv_obj_add_event_cb(button, sheet_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)index);
    s_sheet_box[index] = button;
    return button;
}

static void probe_pane_deleted(lv_event_t *e) {
    (void)e;
    for (int i = 0; i < 4; i++)
        s_sheet_box[i] = NULL;
}

lv_obj_t *ps_calibrate_probe_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    int32_t active = clamp_sheet_index(model != NULL ? model->active_sheet : 0);
    for (int i = 0; i < 4; i++)
        s_sheet_box[i] = NULL;

    lv_obj_t *pane = ps_calibrate_scroll_col(parent);
    {
        const ps_calibration *cal = model ? &model->cal : NULL;
        if (cal != NULL && cal->probe_z_valid) {
            char caption[48];
            char text[48];
            snprintf(caption, sizeof(caption), PS_UI_TR(printer_cfg_format), cal->probe_section);
            snprintf(text, sizeof(text), PS_UI_TR(z_offset_format), (double)cal->probe_z_offset);
            (void)ps_calibrate_info_card(pane, caption, text);
        } else {
            (void)ps_calibrate_info_card(pane, PS_UI_TR(saved_probe_offset),
                                         PS_UI_TR(probe_offset_unavailable));
        }
    }
    bool can_probe = model && (model->caps.flags & PS_CAP_PROBE);
    bool can_level =
        model && (model->caps.flags & PS_CAP_SCREWS_TILT) &&
        (model->firmware == PS_FIRMWARE_KLIPPER || model->firmware == PS_FIRMWARE_KALICO);
    if (can_probe || can_level) {
        lv_obj_t *actions = ps_ui_row(pane);
        lv_obj_set_width(actions, LV_PCT(100));
        ps_ui_pad(actions, 0, 0, ps_ui_m3_space(1));
        if (can_probe)
            ps_calibrate_action_button(actions, PS_UI_TR(probe_calibrate_action), probe_pressed,
                                       NULL, PS_UI_M3_BUTTON_TONAL);
        if (can_level)
            ps_calibrate_action_button(actions, PS_UI_TR(screws_tilt_action), screws_pressed, NULL,
                                       PS_UI_M3_BUTTON_OUTLINED);
        if (can_probe)
            ps_calibrate_action_button(actions, "SAVE_CONFIG", ps_calibrate_save_clicked, NULL,
                                       PS_UI_M3_BUTTON_OUTLINED);
    }
    if (!can_probe || !can_level)
        (void)ps_calibrate_info_card(pane, PS_UI_TR(calibration_availability),
                                     !can_probe && !can_level ? PS_UI_TR(probe_screws_unavailable)
                                     : !can_probe ? PS_UI_TR(probe_calibrate_unavailable)
                                                  : PS_UI_TR(screws_tilt_unavailable));

    ps_card_parts card = ps_ui_card(pane, NULL, PS_UI_M3_CARD_OUTLINED);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(card.body, 0, ps_ui_m3_space(1), 0);

    lv_obj_t *title = ps_ui_label(card.body, PS_UI_TR(build_plate_profiles), PS_UI_M3_TEXT_LABEL,
                                  PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(title, LV_PCT(100));

    lv_obj_t *grid = ps_ui_col(card.body);
    lv_obj_set_width(grid, LV_PCT(100));
    ps_ui_pad(grid, 0, ps_ui_m3_space(1), 0);
    for (int row = 0; row < 2; row++) {
        lv_obj_t *line = ps_ui_row(grid);
        lv_obj_set_width(line, LV_PCT(100));
        ps_ui_pad(line, 0, 0, ps_ui_m3_space(1));
        sheet_box_create(line, row * 2, model, row * 2 == active);
        sheet_box_create(line, row * 2 + 1, model, row * 2 + 1 == active);
    }
    highlight_sheets(active);
    lv_obj_add_event_cb(pane, probe_pane_deleted, LV_EVENT_DELETE, NULL);
    return pane;
}
