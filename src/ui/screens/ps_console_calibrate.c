/*
 * Purpose: Console calibrate pane: sub-pills and Bed Mesh / Shaper / Sheets / Heater panes.
 * Ownership: Creates children under caller's parent; static pane and sub-tab tracking.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; sub-pane modules reset on rebuild/delete.
 * Related: ui/screens/ps_console.c, ps_console_calibrate_int.h, libs/m3e/ps_ui_m3_tokens.h
 */
#include "ui/screens/ps_console_calibrate.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_console_calibrate_int.h"
#include "ui/screens/ps_console_mesh.h"
#include "ui/widgets/ps_ui_widgets.h"

static lv_obj_t *s_panes[4];
static uint32_t s_sub_tab;

static void sub_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0)
        index = 0;
    if (index > 3)
        index = 3;
    uint32_t previous = s_sub_tab;
    s_sub_tab = (uint32_t)index;
    lv_obj_t *chip = lv_event_get_current_target(e);
    ps_ui_segment_select(lv_obj_get_parent(chip), previous, s_sub_tab);
    for (int i = 0; i < 4; i++) {
        if (s_panes[i])
            lv_obj_set_hidden(s_panes[i], i != index);
    }
    if (previous != s_sub_tab)
        ps_ui_tab_transition(s_panes[index]);
}

static void pane_deleted(lv_event_t *e) {
    (void)e;
    for (int i = 0; i < 4; i++)
        s_panes[i] = NULL;
    ps_calibrate_heaters_end();
}

static lv_obj_t *bed_mesh_tab(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    const ps_calibration *cal = model ? &model->cal : NULL;
    lv_obj_t *wrap = ps_calibrate_scroll_col(parent);
    if (!cal || !cal->bed_mesh_present || !cal->mesh_min_valid || !cal->mesh_max_valid) {
        (void)ps_calibrate_info_card(wrap, "printer.cfg bed_mesh", "Mesh settings unavailable");
    } else {
        char text[192];
        int used = snprintf(text, sizeof(text), "Mesh %.1f,%.1f to %.1f,%.1f mm", cal->mesh_min_x,
                            cal->mesh_min_y, cal->mesh_max_x, cal->mesh_max_y);
        if (cal->mesh_count_valid && used > 0 && (size_t)used < sizeof(text)) {
            used += snprintf(text + used, sizeof(text) - (size_t)used, " | Probe %ux%u",
                             cal->probe_count_x, cal->probe_count_y);
        }
        if (cal->mesh_algorithm[0] != '\0' && used > 0 && (size_t)used < sizeof(text)) {
            (void)snprintf(text + used, sizeof(text) - (size_t)used, " | %.15s",
                           cal->mesh_algorithm);
        }
        (void)ps_calibrate_info_card(wrap, "printer.cfg bed_mesh", text);
    }
    (void)ps_console_mesh_pane(wrap, ctx);
    return wrap;
}

static void availability_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    const ps_ui_model *model = ps_ui_model_get();
    const char *message = "";
    if (!model || model->link_state != PS_LINK_LIVE || model->link_stale)
        message = "Printer connection unavailable";
    else if (!model->control_enabled || !ps_ui_intent_control())
        message = "Read-only session";
    else if (ps_print_state_is_active(model->snap.state))
        message = "Calibration is available when the printer is idle";
    lv_obj_t *notice = lv_observer_get_target_obj(observer);
    ps_ui_label_set_if_changed(notice, message);
    lv_obj_set_hidden(notice, !*message);
}

lv_obj_t *ps_console_calibrate_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, ps_ui_m3_space(1), 0);
    if (!ps_policy_allow_calibration()) {
        ps_ui_caption(root, "Calibration is disabled by OEM policy.",
                      PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        return root;
    }
    bool kalico = ctx->model != NULL && ctx->model->firmware == PS_FIRMWARE_KALICO &&
                  (ctx->model->caps.flags & PS_CAP_MPC);
    const char *pills_kalico[] = {"Bed Mesh", "Input Shaper", "Probe & Sheets",
                                  "PID / MPC & Level"};
    const char *pills_classic[] = {"Bed Mesh", "Input Shaper", "Probe & Sheets", "PID & Level"};
    lv_obj_t *seg =
        ps_ui_segment(root, kalico ? pills_kalico : pills_classic, 4, s_sub_tab, sub_selected);
    ps_ui_segment_fill(seg);
    lv_obj_set_height(seg, ps_ui_m3_scale_px(32));
    for (uint32_t i = 0; i < lv_obj_get_child_count(seg); i++) {
        lv_obj_t *chip = lv_obj_get_child(seg, (int32_t)i);
        lv_obj_set_height(chip, ps_ui_m3_scale_px(24));
        ps_ui_text_font(lv_obj_get_child(chip, 0), &lv_font_montserrat_10);
    }

    lv_obj_t *notice = ps_ui_caption(root, "", PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(notice, LV_PCT(100));
    lv_subject_add_observer_obj(ps_subj_state, availability_changed, notice, NULL);
    lv_subject_add_observer_obj(ps_subj_link, availability_changed, notice, NULL);

    s_panes[0] = bed_mesh_tab(root, ctx);
    s_panes[1] = ps_calibrate_shaper_pane(root, ctx);
    s_panes[2] = ps_calibrate_probe_pane(root, ctx);
    s_panes[3] = ps_calibrate_pid_pane(root, ctx);
    for (int i = 0; i < 4; i++) {
        lv_obj_set_flex_grow(s_panes[i], 1);
        lv_obj_set_hidden(s_panes[i], i != (int32_t)s_sub_tab);
    }
    lv_obj_add_event_cb(root, pane_deleted, LV_EVENT_DELETE, NULL);
    return root;
}
