/*
 * Purpose: Console calibrate pane: sub-pills, isometric bed mesh and calibration actions.
 * Ownership: Creates children under the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; mesh data is rebuilt with the pane.
 * Related: ui/screens/ps_console.c, libs/m3e/m3e_viz.h
 */
#include "ui/screens/ps_console_calibrate.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static lv_obj_t *s_panes[4];

static void sub_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    for (int i = 0; i < 4; i++) {
        if (s_panes[i])
            lv_obj_set_hidden(s_panes[i], i != index);
    }
}

static void pane_deleted(lv_event_t *e) {
    (void)e;
    for (int i = 0; i < 4; i++)
        s_panes[i] = NULL;
}

static void intent_pressed(lv_event_t *e) {
    ps_intent_kind kind = (ps_intent_kind)(intptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_make(kind));
}

static ps_command_intent s_pending;

static float heater_target(ps_heater_target target) {
    const ps_ui_model *model = ps_ui_model_get();
    float value = 0.0f;
    if (model != NULL) {
        value = target == PS_HEATER_BED ? model->snap.bed.target_c : model->snap.hotend.target_c;
    }
    if (value <= 0.0f)
        value = target == PS_HEATER_BED ? 60.0f : 210.0f;
    if (target == PS_HEATER_BED) {
        if (value > PS_INTENT_MAX_BED_C)
            value = PS_INTENT_MAX_BED_C;
    } else if (value < PS_INTENT_MIN_EXTRUDE_C) {
        value = PS_INTENT_MIN_EXTRUDE_C;
    } else if (value > PS_INTENT_MAX_TOOLHEAD_C) {
        value = PS_INTENT_MAX_TOOLHEAD_C;
    }
    return value;
}

static void pid_pressed(lv_event_t *e) {
    ps_heater_target target = (ps_heater_target)(intptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_pid_calibrate(target, heater_target(target)));
}

static void confirm_submit(void *user_data) {
    (void)user_data;
    s_pending.confirmed = true;
    (void)ps_ui_intent_submit(s_pending);
}

static void ask(const char *title, const char *message, const char *action,
                ps_command_intent intent) {
    s_pending = intent;
    m3e_confirm_dialog(ps_ui_layer(), title, message, action, "Back", confirm_submit, NULL);
}

static void shaper_pressed(lv_event_t *e) {
    char axis = (char)(intptr_t)lv_event_get_user_data(e);
    ask("Input shaper?", "Runs SHAPER_CALIBRATE on this axis; the toolhead will move.", "Calibrate",
        ps_intent_input_shaper(axis));
}

static void probe_pressed(lv_event_t *e) {
    (void)e;
    ask("Probe calibrate?", "The nozzle probes the bed to set the probe Z offset.", "Probe",
        ps_intent_probe_calibrate());
}

static void save_pressed(lv_event_t *e) {
    (void)e;
    ask("Save config?", "Writes printer config; a firmware restart is required.", "Save",
        ps_intent_save_config());
}

static void mpc_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(
        ps_intent_mpc_calibrate(PS_HEATER_TOOLHEAD, heater_target(PS_HEATER_TOOLHEAD)));
}

static lv_obj_t *action_button(lv_obj_t *parent, const char *label, lv_event_cb_t cb, void *data,
                               m3e_button_variant_t variant) {
    lv_obj_t *button = m3e_button_create(parent, label, variant);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 34);
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, 6);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

static lv_obj_t *mesh_pane(lv_obj_t *parent) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(1), 0);
    ps_card_parts card = ps_ui_card(pane, "Bed mesh", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    ps_ui_card_fill(&card);
    lv_obj_t *viz = m3e_mesh_create(card.body, 8, 8);
    lv_obj_set_size(viz, LV_PCT(100), LV_PCT(100));
    for (int32_t r = 0; r < 8; r++)
        for (int32_t c = 0; c < 8; c++)
            m3e_mesh_set_point(viz, c, r, (float)((c - 3) * (c - 3) - (r - 3)) * 0.05f);
    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    (void)ps_ui_chip(row, "FRONT - Y MIN", M3E_ROLE_PRIMARY_CONTAINER,
                     M3E_ROLE_ON_PRIMARY_CONTAINER);
    (void)ps_ui_chip(row, "Preview", M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_caption(row, "Mesh preview - run Bed Mesh to refresh", M3E_ROLE_ON_SURFACE_VARIANT);
    action_button(row, "Probe", intent_pressed, (void *)(intptr_t)PS_INTENT_BED_MESH_CALIBRATE,
                  M3E_BUTTON_FILLED);
    return pane;
}

static lv_obj_t *shaper_pane(lv_obj_t *parent) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(2), 0);
    lv_obj_t *text = ps_ui_label(pane,
                                 "Resonance calibration moves each axis and measures ringing. "
                                 "Confirm the toolhead path is clear before starting.",
                                 M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(text, LV_PCT(100));
    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(2));
    action_button(row, "SHAPER_CALIBRATE X", shaper_pressed, (void *)(intptr_t)'X',
                  M3E_BUTTON_TONAL);
    action_button(row, "SHAPER_CALIBRATE Y", shaper_pressed, (void *)(intptr_t)'Y',
                  M3E_BUTTON_TONAL);
    return pane;
}

static lv_obj_t *probe_pane(lv_obj_t *parent) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(2), 0);
    lv_obj_t *text = ps_ui_label(pane,
                                 "Probe calibration maps the nozzle to the bed probe. Sheets "
                                 "must be loaded before probing.",
                                 M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(text, LV_PCT(100));
    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(2));
    action_button(row, "PROBE_CALIBRATE", probe_pressed, NULL, M3E_BUTTON_FILLED);
    action_button(row, "SAVE_CONFIG", save_pressed, NULL, M3E_BUTTON_OUTLINED);
    return pane;
}

static lv_obj_t *pid_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(2), 0);
    lv_obj_t *text = ps_ui_label(pane,
                                 "PID tunes heaters at their current target. MPC uses Kalico's "
                                 "filament feedforward model.",
                                 M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(text, LV_PCT(100));
    lv_obj_t *row1 = ps_ui_row(pane);
    lv_obj_set_width(row1, LV_PCT(100));
    ps_ui_pad(row1, 0, 0, m3e_space(2));
    action_button(row1, "PID toolhead", pid_pressed, (void *)(intptr_t)PS_HEATER_TOOLHEAD,
                  M3E_BUTTON_TONAL);
    action_button(row1, "PID bed", pid_pressed, (void *)(intptr_t)PS_HEATER_BED, M3E_BUTTON_TONAL);
    lv_obj_t *row2 = ps_ui_row(pane);
    lv_obj_set_width(row2, LV_PCT(100));
    ps_ui_pad(row2, 0, 0, m3e_space(2));
    if (ctx->guard.firmware == PS_FIRMWARE_KALICO)
        action_button(row2, "MPC_CALIBRATE toolhead", mpc_pressed, NULL, M3E_BUTTON_OUTLINED);
    action_button(row2, "SAVE_CONFIG", save_pressed, NULL, M3E_BUTTON_OUTLINED);
    return pane;
}

lv_obj_t *ps_console_calibrate_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);
    const char *pills[] = {"Bed Mesh", "Input Shaper", "Probe & Sheets", "PID & Level"};
    lv_obj_t *seg = ps_ui_segment(root, pills, 4, 0, sub_selected);
    lv_obj_set_width(seg, LV_PCT(100));

    s_panes[0] = mesh_pane(root);
    s_panes[1] = shaper_pane(root);
    s_panes[2] = probe_pane(root);
    s_panes[3] = pid_pane(root, ctx);
    for (int i = 0; i < 4; i++) {
        lv_obj_set_flex_grow(s_panes[i], 1);
        lv_obj_set_hidden(s_panes[i], i != 0);
    }
    lv_obj_add_event_cb(root, pane_deleted, LV_EVENT_DELETE, NULL);
    return root;
}
