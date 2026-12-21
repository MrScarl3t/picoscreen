/*
 * Purpose: Console calibrate pane: sub-pills and Bed Mesh / Shaper / Sheets / PID panes.
 * Ownership: Creates children under caller's parent; static pane and sub-tab tracking.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; sub-pane modules reset on rebuild/delete.
 * Related: ui/screens/ps_console.c, ps_console_calibrate_int.h, libs/m3e/m3e_tokens.h
 */
#include "ui/screens/ps_console_calibrate.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_util.h"
#include "ui/screens/ps_console_calibrate_int.h"
#include "ui/screens/ps_console_mesh.h"

static lv_obj_t *s_panes[4];
static uint32_t s_sub_tab;

static void exclusive_chip(lv_event_t *e) {
    lv_obj_t *chip = lv_event_get_current_target(e);
    lv_obj_t *bar = lv_obj_get_parent(chip);
    if (!bar)
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
        lv_obj_t *child = lv_obj_get_child(bar, (int32_t)i);
        lv_obj_t *label = lv_obj_get_child(child, 0);
        if (child == chip) {
            lv_obj_add_state(child, LV_STATE_CHECKED);
            if (label)
                lv_obj_add_state(label, LV_STATE_CHECKED);
        } else {
            lv_obj_remove_state(child, LV_STATE_CHECKED);
            if (label)
                lv_obj_remove_state(label, LV_STATE_CHECKED);
        }
    }
}

static void sub_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    exclusive_chip(e);
    if (index < 0)
        index = 0;
    if (index > 3)
        index = 3;
    s_sub_tab = (uint32_t)index;
    for (int i = 0; i < 4; i++) {
        if (s_panes[i])
            lv_obj_set_hidden(s_panes[i], i != index);
    }
}

static void pane_deleted(lv_event_t *e) {
    (void)e;
    for (int i = 0; i < 4; i++)
        s_panes[i] = NULL;
    ps_calibrate_heaters_end();
}

static void bed_mesh_confirm(lv_event_t *e) {
    (void)e;
    ps_calibrate_ask("Bed mesh calibrate?", "Probes the bed and saves a new bed mesh profile.",
                     "Calibrate", ps_intent_bed_mesh_calibrate());
}

static lv_obj_t *bed_mesh_tab(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    const ps_calibration *cal = model ? &model->cal : NULL;
    lv_obj_t *wrap = ps_ui_col(parent);
    lv_obj_set_size(wrap, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(wrap, true);
    lv_obj_set_scroll_dir(wrap, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(wrap, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(wrap, 0, m3e_space(1), 0);
    if (cal == NULL || !cal->bed_mesh_present || !cal->mesh_min_valid || !cal->mesh_max_valid) {
        (void)ps_calibrate_suggestion_card(wrap, "Not calibrated in printer.cfg - tap to calibrate",
                                           "Calibrate Bed Mesh", bed_mesh_confirm, NULL);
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
    {
        lv_obj_t *mesh = ps_console_mesh_pane(wrap, ctx);
        lv_obj_set_size(mesh, LV_PCT(100), LV_PCT(100));
        lv_obj_set_flex_grow(mesh, 0);
    }
    return wrap;
}

lv_obj_t *ps_console_calibrate_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);
    if (!ps_policy_allow_calibration()) {
        ps_ui_caption(root, "Calibration is disabled by OEM policy.", M3E_ROLE_ON_SURFACE_VARIANT);
        return root;
    }
    bool kalico = ctx->model != NULL && ctx->model->firmware == PS_FIRMWARE_KALICO;
    const char *pills_kalico[] = {"Bed Mesh", "Input Shaper", "Probe & Sheets",
                                  "PID / MPC & Level"};
    const char *pills_classic[] = {"Bed Mesh", "Input Shaper", "Probe & Sheets", "PID & Level"};
    lv_obj_t *seg =
        ps_ui_segment(root, kalico ? pills_kalico : pills_classic, 4, s_sub_tab, sub_selected);
    ps_ui_segment_fill(seg);
    lv_obj_set_height(seg, m3e_scale_px(32));
    for (uint32_t i = 0; i < lv_obj_get_child_count(seg); i++) {
        lv_obj_t *chip = lv_obj_get_child(seg, (int32_t)i);
        lv_obj_set_height(chip, m3e_scale_px(24));
        ps_ui_text_font(lv_obj_get_child(chip, 0), &lv_font_montserrat_10);
    }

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
