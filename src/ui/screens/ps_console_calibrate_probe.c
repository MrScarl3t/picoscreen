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
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static const char *const SHEET_NAMES[4] = {"Textured PEI", "Smooth PEI", "CryoGrip", "G10"};
static lv_obj_t *s_sheet_box[4];
static lv_obj_t *s_sheet_name[4];
static lv_obj_t *s_sheet_offset[4];

static int32_t clamp_sheet_index(int32_t index) {
    if (index < 0)
        return 0;
    if (index > 3)
        return 3;
    return index;
}

static void highlight_sheets(int32_t active) {
    for (int i = 0; i < 4; i++) {
        if (!s_sheet_box[i])
            continue;
        bool on = i == active;
        m3e_role_t bg = on ? M3E_ROLE_PRIMARY_CONTAINER : M3E_ROLE_SURFACE_LOW;
        m3e_role_t outline = on ? M3E_ROLE_PRIMARY : M3E_ROLE_OUTLINE_VARIANT;
        m3e_role_t fg = on ? M3E_ROLE_ON_PRIMARY_CONTAINER : M3E_ROLE_ON_SURFACE;
        m3e_style_apply_fill(s_sheet_box[i], bg);
        m3e_style_apply_outline(s_sheet_box[i], outline);
        if (s_sheet_name[i])
            m3e_style_apply_fg(s_sheet_name[i], fg);
        if (s_sheet_offset[i])
            m3e_style_apply_fg(s_sheet_offset[i], fg);
    }
}

static void sheet_pressed(lv_event_t *e) {
    int32_t index = clamp_sheet_index((int32_t)(intptr_t)lv_event_get_user_data(e));
    const ps_ui_model *model = ps_ui_model_get();
    if (!ps_calibrate_available() || !(model->caps.flags & PS_CAP_GCODE_MOVE) ||
        !ps_policy_setting_key_allowed("features.active_sheet"))
        return;
    float offset_mm = (float)model->sheet_offsets_milli[index] / 1000.0f;
    if (ps_ui_intent_submit(ps_intent_zoffset_abs(offset_mm)) != PS_OK)
        return;
    ps_ui_notify_setting(PS_UI_SETTING_ACTIVE_SHEET, index);
    highlight_sheets(index);
    char text[64];
    snprintf(text, sizeof(text), "Sheet: %s", SHEET_NAMES[index]);
    ps_ui_toast_show(text, 2200, false);
}

static void probe_pressed(lv_event_t *e) {
    (void)e;
    ps_calibrate_ask("Probe calibrate?",
                     "The toolhead will probe the bed. Finish in Terminal with TESTZ and ACCEPT, "
                     "or cancel with ABORT.",
                     "Probe", ps_intent_probe_calibrate());
}

static void screws_pressed(lv_event_t *e) {
    (void)e;
    ps_calibrate_ask("Screws tilt?",
                     "Probes the bed at each screw position and reports the adjustments.",
                     "Confirm", ps_intent_screws_tilt_calculate());
}

static lv_obj_t *sheet_box_create(lv_obj_t *parent, int32_t index, const ps_ui_model *model) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_height(box, 48);
    lv_obj_set_width(box, 0);
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_scrollable(box, false);
    bool can_apply = model && (model->caps.flags & PS_CAP_GCODE_MOVE) &&
                     ps_policy_setting_key_allowed("features.active_sheet");
    lv_obj_set_clickable(box, can_apply);
    if (can_apply)
        ps_calibrate_gate(box);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, m3e_space(1), 0, m3e_space(1));
    m3e_style_apply_fill(box, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(box, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(box, M3E_SHAPE_MD);
    lv_obj_add_event_cb(box, sheet_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)index);

    lv_obj_t *name = ps_ui_label(box, SHEET_NAMES[index], M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(name, &lv_font_montserrat_12);
    lv_obj_t *offset_label = ps_ui_label(box, "", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(offset_label, &lv_font_montserrat_10);
    int32_t milli = model != NULL ? model->sheet_offsets_milli[index] : 0;
    char offset_text[24];
    snprintf(offset_text, sizeof(offset_text), "%+.3f mm", (double)milli / 1000.0);
    lv_label_set_text(offset_label, offset_text);
    s_sheet_box[index] = box;
    s_sheet_name[index] = name;
    s_sheet_offset[index] = offset_label;
    return box;
}

static void probe_pane_deleted(lv_event_t *e) {
    (void)e;
    for (int i = 0; i < 4; i++) {
        s_sheet_box[i] = NULL;
        s_sheet_name[i] = NULL;
        s_sheet_offset[i] = NULL;
    }
}

lv_obj_t *ps_calibrate_probe_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    int32_t active = clamp_sheet_index(model != NULL ? model->active_sheet : 0);
    for (int i = 0; i < 4; i++) {
        s_sheet_box[i] = NULL;
        s_sheet_name[i] = NULL;
        s_sheet_offset[i] = NULL;
    }

    lv_obj_t *pane = ps_calibrate_scroll_col(parent);
    {
        const ps_calibration *cal = model ? &model->cal : NULL;
        if (cal != NULL && cal->probe_z_valid) {
            char caption[48];
            char text[48];
            snprintf(caption, sizeof(caption), "printer.cfg %.15s", cal->probe_section);
            snprintf(text, sizeof(text), "Z-offset %+.3f mm", (double)cal->probe_z_offset);
            (void)ps_calibrate_info_card(pane, caption, text);
        } else {
            (void)ps_calibrate_info_card(pane, "Saved probe offset", "Probe offset unavailable");
        }
    }
    bool can_probe = model && (model->caps.flags & PS_CAP_PROBE);
    bool can_level =
        model && (model->caps.flags & PS_CAP_SCREWS_TILT) &&
        (model->firmware == PS_FIRMWARE_KLIPPER || model->firmware == PS_FIRMWARE_KALICO);
    if (can_probe || can_level) {
        lv_obj_t *actions = ps_ui_row(pane);
        lv_obj_set_width(actions, LV_PCT(100));
        ps_ui_pad(actions, 0, 0, m3e_space(1));
        if (can_probe)
            ps_calibrate_action_button(actions, "Probe Calibrate", probe_pressed, NULL,
                                       M3E_BUTTON_TONAL);
        if (can_level)
            ps_calibrate_action_button(actions, "Screws Tilt", screws_pressed, NULL,
                                       M3E_BUTTON_OUTLINED);
        if (can_probe)
            ps_calibrate_action_button(actions, "SAVE_CONFIG", ps_calibrate_save_clicked, NULL,
                                       M3E_BUTTON_OUTLINED);
    }
    if (!can_probe || !can_level)
        (void)ps_calibrate_info_card(pane, "Calibration availability",
                                     !can_probe && !can_level ? "Probe and screws tilt unavailable"
                                     : !can_probe             ? "Probe calibration unavailable"
                                                              : "Screws tilt unavailable");

    ps_card_parts card = ps_ui_card(pane, NULL, M3E_CARD_OUTLINED);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(card.body, 0, m3e_space(1), 0);

    lv_obj_t *title = ps_ui_label(card.body, "Build Plate / Sheet Z-Offset Profiles",
                                  M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(title, LV_PCT(100));

    lv_obj_t *grid = ps_ui_col(card.body);
    lv_obj_set_width(grid, LV_PCT(100));
    ps_ui_pad(grid, 0, m3e_space(1), 0);
    for (int row = 0; row < 2; row++) {
        lv_obj_t *line = ps_ui_row(grid);
        lv_obj_set_width(line, LV_PCT(100));
        ps_ui_pad(line, 0, 0, m3e_space(1));
        sheet_box_create(line, row * 2, model);
        sheet_box_create(line, row * 2 + 1, model);
    }
    highlight_sheets(active);
    lv_obj_add_event_cb(pane, probe_pane_deleted, LV_EVENT_DELETE, NULL);
    return pane;
}
