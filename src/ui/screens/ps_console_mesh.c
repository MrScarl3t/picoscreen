/*
 * Purpose: Console Bed Mesh pane: live Moonraker mesh, profile label, probe/load/clear.
 * Ownership: Creates children under the caller's parent; mesh viz/dims tracked statically.
 * Threading: Single UI thread; mesh updates defer screen rebuilds through lv_async_call.
 * Lifetime: Widgets are LVGL-owned; observer auto-detaches with the pane.
 * Related: ui/screens/ps_console_mesh.h, ui/ps_subjects.h, libs/m3e/ps_ui_m3_viz.h
 */
#include "ui/screens/ps_console_mesh.h"
#include "ui/screens/ps_console_calibrate_int.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_text_keyboard.h"
#include "ui/widgets/ps_ui_widgets.h"
#include "ui/widgets/ps_viz_mesh.h"

static lv_obj_t *s_mesh_pane, *s_mesh_body, *s_mesh_viz;
static uint8_t s_rows;
static uint8_t s_cols;
static bool s_valid;
static bool s_refresh_pending;

static bool mesh_available(const ps_snapshot *snap) {
    return snap != NULL && snap->mesh_valid && snap->mesh_rows >= 2 && snap->mesh_cols >= 2 &&
           snap->mesh_rows <= PS_MESH_MAX && snap->mesh_cols <= PS_MESH_MAX;
}

static void fill_mesh(lv_obj_t *viz, const ps_snapshot *snap) {
    int32_t rows = snap->mesh_rows;
    int32_t cols = snap->mesh_cols;
    ps_viz_mesh_clear(viz);
    for (int32_t r = 0; r < rows; r++)
        for (int32_t c = 0; c < cols; c++)
            ps_viz_mesh_set_point(viz, c, r, snap->mesh[r][c]);
}

static void update_mesh_body(const ps_snapshot *snap);

static void mesh_refresh_async(void *user) {
    (void)user;
    s_refresh_pending = false;
    if (s_mesh_body)
        update_mesh_body(&ps_ui_model_get()->snap);
}

static void cancel_refresh(void) {
    if (s_refresh_pending)
        lv_async_call_cancel(mesh_refresh_async, NULL);
    s_refresh_pending = false;
}

static void mesh_seq_observer(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    if (lv_observer_get_target(observer) != s_mesh_pane)
        return;
    const ps_ui_model *model = ps_ui_model_get();
    const ps_snapshot *snap = model ? &model->snap : NULL;
    bool valid = mesh_available(snap);
    if (!valid) {
        if (s_valid) {
            if (!s_refresh_pending) {
                s_refresh_pending = lv_async_call(mesh_refresh_async, NULL) == LV_RESULT_OK;
            }
        }
        return;
    }
    if (s_valid && s_mesh_viz && snap->mesh_rows == s_rows && snap->mesh_cols == s_cols) {
        fill_mesh(s_mesh_viz, snap);
        return;
    }
    if (!s_refresh_pending) {
        s_refresh_pending = lv_async_call(mesh_refresh_async, NULL) == LV_RESULT_OK;
    }
}

static void mesh_pane_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_mesh_pane)
        return;
    s_mesh_pane = NULL;
    s_mesh_body = NULL;
    s_mesh_viz = NULL;
    s_rows = 0;
    s_cols = 0;
    s_valid = false;
    cancel_refresh();
}

static bool mesh_control_available(void) {
    return ps_calibrate_available() && (ps_ui_model_get()->caps.flags & PS_CAP_BED_MESH);
}

static void probe_pressed(lv_event_t *e) {
    (void)e;
    if (mesh_control_available())
        ps_calibrate_ask("Calibrate bed mesh?", "The toolhead will move and probe the bed.",
                         "Confirm", ps_intent_bed_mesh_calibrate());
}

static bool mesh_profile_name_valid(const char *name) {
    size_t length = strlen(name);
    if (!length || length >= PS_NAME_MAX || name[0] == ' ' || name[length - 1] == ' ')
        return false;
    for (const char *p = name; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < ' ' || c == 127 || c == '"' || c == '\'' || c == '\\' || c == ';' || c == '#')
            return false;
    }
    return true;
}

static void mesh_profile_command(lv_event_t *e, bool save) {
    if (!mesh_control_available() || (save && !ps_ui_model_get()->snap.mesh_valid))
        return;
    lv_obj_t *input = lv_event_get_user_data(e);
    const char *profile = lv_textarea_get_text(input);
    char cmd[PS_GCODE_MAX];
    if (!mesh_profile_name_valid(profile)) {
        ps_ui_toast_show("Invalid mesh profile name", 2200, true);
        return;
    }
    int written =
        snprintf(cmd, sizeof(cmd), "BED_MESH_PROFILE %s=\"%s\"", save ? "SAVE" : "LOAD", profile);
    if (written < 0 || (size_t)written >= sizeof(cmd)) {
        ps_ui_toast_show("Mesh profile name is too long", 2200, true);
        return;
    }
    if (save)
        ps_calibrate_ask("Save mesh profile?", "Staged mesh changes are written by Save Config.",
                         "Save profile", ps_intent_gcode(cmd));
    else
        (void)ps_ui_intent_submit(ps_intent_gcode(cmd));
}

static void mesh_load_pressed(lv_event_t *e) {
    mesh_profile_command(e, false);
}

static void mesh_save_pressed(lv_event_t *e) {
    mesh_profile_command(e, true);
}

static void mesh_clear_pressed(lv_event_t *e) {
    (void)e;
    if (mesh_control_available() && ps_ui_model_get()->snap.mesh_valid)
        (void)ps_ui_intent_submit(ps_intent_gcode("BED_MESH_CLEAR"));
}

static void mesh_active_gate(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *button = lv_observer_get_target_obj(observer);
    lv_obj_set_state(button, LV_STATE_DISABLED,
                     !ps_calibrate_available() || !ps_ui_model_get()->snap.mesh_valid);
}

static void mesh_bind_active(lv_obj_t *button) {
    lv_subject_add_observer_obj(ps_subj_state, mesh_active_gate, button, NULL);
    lv_subject_add_observer_obj(ps_subj_link, mesh_active_gate, button, NULL);
    lv_subject_add_observer_obj(ps_subj_mesh_seq, mesh_active_gate, button, NULL);
}

static void mesh_actions(lv_obj_t *pane, const ps_snapshot *snap) {
    lv_obj_t *entry = ps_ui_row(pane);
    lv_obj_set_width(entry, LV_PCT(100));
    ps_ui_pad(entry, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *input = lv_textarea_create(entry);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, PS_NAME_MAX - 1);
    lv_textarea_set_placeholder_text(input, "Mesh profile name");
    if (memchr(snap->mesh_profile, 0, sizeof(snap->mesh_profile)) &&
        mesh_profile_name_valid(snap->mesh_profile))
        lv_textarea_set_text(input, snap->mesh_profile);
    ps_ui_input_style(input);
    lv_obj_set_width(input, 0);
    lv_obj_set_flex_grow(input, 1);

    (void)ps_text_keyboard_toggle_button(entry, pane, input);

    lv_obj_t *actions = ps_ui_row(pane);
    lv_obj_set_width(actions, LV_PCT(100));
    ps_ui_pad(actions, 0, 0, ps_ui_m3_space(1));
    ps_calibrate_action_button(actions, "Load", mesh_load_pressed, input, PS_UI_M3_BUTTON_TONAL);
    mesh_bind_active(ps_calibrate_action_button(actions, "Save profile", mesh_save_pressed, input,
                                                PS_UI_M3_BUTTON_OUTLINED));
    mesh_bind_active(ps_calibrate_action_button(actions, "Clear", mesh_clear_pressed, NULL,
                                                PS_UI_M3_BUTTON_OUTLINED));

    lv_obj_t *calibrate = ps_ui_row(pane);
    lv_obj_set_width(calibrate, LV_PCT(100));
    ps_ui_pad(calibrate, 0, 0, ps_ui_m3_space(1));
    ps_calibrate_action_button(calibrate, "Probe", probe_pressed, NULL, PS_UI_M3_BUTTON_FILLED);
    ps_calibrate_action_button(calibrate, "SAVE_CONFIG", ps_calibrate_save_clicked, NULL,
                               PS_UI_M3_BUTTON_OUTLINED);
}

static lv_obj_t *mesh_empty_state(lv_obj_t *parent) {
    lv_obj_t *box = ps_ui_col(parent);
    lv_obj_set_size(box, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, ps_ui_m3_space(1), 0);
    ps_ui_label(box, "No probed mesh yet", PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_caption(box, "Run Bed Mesh to probe the bed", PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    return box;
}

static void update_mesh_body(const ps_snapshot *snap) {
    lv_obj_clean(s_mesh_body);
    s_mesh_viz = NULL;
    s_valid = mesh_available(snap);
    if (!s_valid) {
        mesh_empty_state(s_mesh_body);
        return;
    }
    s_rows = snap->mesh_rows;
    s_cols = snap->mesh_cols;
    s_mesh_viz = ps_viz_mesh_create(s_mesh_body, s_cols, s_rows);
    lv_obj_set_size(s_mesh_viz, LV_PCT(100), LV_PCT(100));
    fill_mesh(s_mesh_viz, snap);
}

lv_obj_t *ps_console_mesh_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    const ps_ui_model *model = ps_ui_model_get();
    const ps_snapshot *snap = model ? &model->snap : NULL;
    lv_obj_t *pane = ps_ui_col(parent);
    if (!pane)
        return NULL;
    lv_obj_set_size(pane, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_pad(pane, 0, ps_ui_m3_space(1), 0);
    cancel_refresh();
    s_mesh_pane = pane;
    s_mesh_body = NULL;
    s_mesh_viz = NULL;
    s_rows = 0;
    s_cols = 0;
    s_valid = false;

    if (!model || !(model->caps.flags & PS_CAP_BED_MESH)) {
        (void)ps_calibrate_info_card(pane, "Bed mesh unavailable", "No bed_mesh object reported");
        lv_obj_add_event_cb(pane, mesh_pane_deleted, LV_EVENT_DELETE, NULL);
        return pane;
    }

    ps_card_parts card = ps_ui_card(pane, "Bed mesh", PS_UI_M3_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, ps_ui_m3_scale_px(144));
    ps_ui_card_fill(&card);

    s_mesh_body = card.body;
    update_mesh_body(snap);

    lv_obj_t *info = ps_ui_row(pane);
    lv_obj_set_width(info, LV_PCT(100));
    ps_ui_pad(info, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *front = ps_ui_chip(info, "FRONT - Y MIN", PS_UI_M3_ROLE_PRIMARY_CONTAINER,
                                 PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
    ps_ui_text_font(front, &lv_font_montserrat_10);
    lv_obj_t *labels = ps_ui_col(info);
    lv_obj_set_flex_grow(labels, 1);
    lv_obj_set_width(labels, 0);
    ps_ui_pad(labels, 0, 0, 0);
    lv_obj_t *prof_row = ps_ui_row(labels);
    lv_obj_set_width(prof_row, LV_PCT(100));
    ps_ui_pad(prof_row, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *caption = ps_ui_caption(prof_row, "Profile", PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    lv_obj_t *profile = ps_ui_bind_str(prof_row, ps_subj_mesh_profile, PS_UI_M3_TEXT_LABEL,
                                       PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(profile, &lv_font_montserrat_10);
    ps_ui_fit(profile);
    lv_obj_set_flex_grow(profile, 1);
    lv_obj_t *source =
        ps_ui_caption(labels, "Moonraker bed mesh", PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(source, &lv_font_montserrat_10);
    ps_ui_fit(source);
    mesh_actions(pane, snap);

    lv_obj_add_event_cb(pane, mesh_pane_deleted, LV_EVENT_DELETE, NULL);
    if (ps_subj_mesh_seq != NULL)
        lv_subject_add_observer_obj(ps_subj_mesh_seq, mesh_seq_observer, pane, NULL);
    return pane;
}
