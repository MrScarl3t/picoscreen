/*
 * Purpose: Console Bed Mesh pane: live Moonraker mesh, profile label, probe/load/clear.
 * Ownership: Creates children under the caller's parent; mesh viz/dims tracked statically.
 * Threading: Single UI thread; mesh updates defer screen rebuilds through lv_async_call.
 * Lifetime: Widgets are LVGL-owned; observer auto-detaches with the pane.
 * Related: ui/screens/ps_console_mesh.h, ui/ps_subjects.h, libs/m3e/m3e_viz.h
 */
#include "ui/screens/ps_console_mesh.h"
#include "ui/screens/ps_console_calibrate_int.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

#define MESH_SNAP_MAX 9

static lv_obj_t *s_mesh_pane, *s_mesh_viz;
static uint8_t s_rows;
static uint8_t s_cols;
static bool s_valid;
static bool s_refresh_pending;

static bool mesh_available(const ps_snapshot *snap) {
    return snap != NULL && snap->mesh_valid && snap->mesh_rows >= 2 && snap->mesh_cols >= 2 &&
           snap->mesh_rows <= MESH_SNAP_MAX && snap->mesh_cols <= MESH_SNAP_MAX;
}

static void fill_mesh(lv_obj_t *viz, const ps_snapshot *snap) {
    int32_t rows = snap->mesh_rows;
    int32_t cols = snap->mesh_cols;
    m3e_mesh_clear(viz);
    for (int32_t r = 0; r < rows; r++)
        for (int32_t c = 0; c < cols; c++)
            m3e_mesh_set_point(viz, c, r, snap->mesh[r][c]);
}

static void mesh_refresh_async(void *user) {
    (void)user;
    s_refresh_pending = false;
    ps_ui_refresh_screen();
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
    s_mesh_viz = NULL;
    s_rows = 0;
    s_cols = 0;
    s_valid = false;
    cancel_refresh();
}

static lv_obj_t *action_button(lv_obj_t *parent, const char *label, lv_event_cb_t cb, void *data,
                               m3e_button_variant_t variant) {
    lv_obj_t *button = m3e_button_create(parent, label, variant);
    lv_obj_set_size(button, 64, 34);
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, 7);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

static void probe_pressed(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_calibration())
        return;
    (void)ps_ui_intent_submit(ps_intent_make(PS_INTENT_BED_MESH_CALIBRATE));
}

static void mesh_load_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *model = ps_ui_model_get();
    const char *profile = model ? model->snap.mesh_profile : "";
    char cmd[96];
    if (profile == NULL || profile[0] == '\0' || strcmp(profile, "None") == 0) {
        ps_ui_toast_show("No mesh profile loaded", 2200, true);
        return;
    }
    const char *end = memchr(profile, 0, sizeof(model->snap.mesh_profile));
    if (!end) {
        ps_ui_toast_show("Invalid mesh profile", 2200, true);
        return;
    }
    for (const char *p = profile; p < end; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 0x20 || c == 0x7f || c == '"' || c == '\\' || c == '\r' || c == '\n') {
            ps_ui_toast_show("Invalid mesh profile", 2200, true);
            return;
        }
    }
    snprintf(cmd, sizeof(cmd), "BED_MESH_PROFILE LOAD=\"%.63s\"", profile);
    (void)ps_ui_intent_submit(ps_intent_gcode(cmd));
}

static void mesh_clear_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_gcode("BED_MESH_CLEAR"));
}

static lv_obj_t *mesh_empty_state(lv_obj_t *parent) {
    lv_obj_t *box = ps_ui_col(parent);
    lv_obj_set_size(box, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, m3e_space(1), 0);
    ps_ui_label(box, "No probed mesh yet", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    ps_ui_caption(box, "Run Bed Mesh to probe the bed", M3E_ROLE_ON_SURFACE_VARIANT);
    return box;
}

lv_obj_t *ps_console_mesh_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    const ps_ui_model *model = ps_ui_model_get();
    const ps_snapshot *snap = model ? &model->snap : NULL;
    lv_obj_t *pane = ps_ui_col(parent);
    if (!pane)
        return NULL;
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(1), 0);
    cancel_refresh();
    s_mesh_pane = pane;
    s_mesh_viz = NULL;
    s_rows = 0;
    s_cols = 0;
    s_valid = false;

    ps_card_parts card = ps_ui_card(pane, "Bed mesh", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    ps_ui_card_fill(&card);

    if (mesh_available(snap)) {
        lv_obj_t *viz = m3e_mesh_create(card.body, snap->mesh_cols, snap->mesh_rows);
        lv_obj_set_size(viz, LV_PCT(100), LV_PCT(100));
        fill_mesh(viz, snap);
        s_mesh_viz = viz;
        s_rows = snap->mesh_rows;
        s_cols = snap->mesh_cols;
        s_valid = true;
    } else {
        mesh_empty_state(card.body);
    }

    lv_obj_t *info = ps_ui_row(pane);
    lv_obj_set_width(info, LV_PCT(100));
    ps_ui_pad(info, 0, 0, m3e_space(1));
    lv_obj_t *front = ps_ui_chip(info, "FRONT - Y MIN", M3E_ROLE_PRIMARY_CONTAINER,
                                 M3E_ROLE_ON_PRIMARY_CONTAINER);
    ps_ui_text_font(front, &lv_font_montserrat_10);
    lv_obj_t *labels = ps_ui_col(info);
    lv_obj_set_flex_grow(labels, 1);
    lv_obj_set_width(labels, 0);
    ps_ui_pad(labels, 0, 0, 0);
    lv_obj_t *prof_row = ps_ui_row(labels);
    lv_obj_set_width(prof_row, LV_PCT(100));
    ps_ui_pad(prof_row, 0, 0, m3e_space(1));
    lv_obj_t *caption = ps_ui_caption(prof_row, "Profile", M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(caption, &lv_font_montserrat_10);
    lv_obj_t *profile =
        ps_ui_bind_str(prof_row, ps_subj_mesh_profile, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(profile, &lv_font_montserrat_10);
    ps_ui_fit(profile);
    lv_obj_set_flex_grow(profile, 1);
    lv_obj_t *source = ps_ui_caption(labels, "Moonraker bed mesh", M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(source, &lv_font_montserrat_10);
    ps_ui_fit(source);
    action_button(info, "Load", mesh_load_pressed, NULL, M3E_BUTTON_TONAL);
    action_button(info, "Clear", mesh_clear_pressed, NULL, M3E_BUTTON_OUTLINED);
    ps_calibrate_gate(action_button(info, "Probe", probe_pressed, NULL, M3E_BUTTON_FILLED));

    lv_obj_add_event_cb(pane, mesh_pane_deleted, LV_EVENT_DELETE, NULL);
    if (ps_subj_mesh_seq != NULL)
        lv_subject_add_observer_obj(ps_subj_mesh_seq, mesh_seq_observer, pane, NULL);
    return pane;
}
