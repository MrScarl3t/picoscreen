/*
 * Purpose: Composes Print: file library list/grids when idle, live job view when printing.
 * Ownership: Creates widgets under the shell content parent.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; progress/labels bind to global subjects.
 * Related: ui/ps_ui.h, ui/screens/ps_modals.c, libs/m3e
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_progress.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

static lv_obj_t *temp_chip(lv_obj_t *parent, lv_subject_t *subject, const char *fmt) {
    lv_obj_t *c = ps_ui_chip(parent, "", M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_ROLE_ON_SURFACE);
    lv_label_bind_text(c, subject, fmt);
    return c;
}

static void file_selected(lv_event_t *e) {
    const char *name = lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_print_start(name));
}

static void view_toggle(lv_event_t *e) {
    (void)e;
    ps_toast(ps_ui_layer(), "Layout switch is preview-only in M2");
}

static lv_obj_t *files_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(2), 0);

    lv_obj_t *toolbar = ps_ui_row(root);
    lv_obj_set_width(toolbar, LV_PCT(100));
    lv_obj_set_flex_align(toolbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *title = ps_ui_label(toolbar, "Print Files", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    (void)title;
    lv_obj_t *views = ps_ui_row(toolbar);
    ps_ui_pad(views, 0, 0, m3e_space(1));
    const char *names[] = {"List", "2x2", "4x2"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn =
            m3e_button_create(views, names[i], i == 1 ? M3E_BUTTON_FILLED : M3E_BUTTON_OUTLINED);
        lv_obj_set_height(btn, 40);
        lv_obj_add_event_cb(btn, view_toggle, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_t *sort = m3e_button_create(toolbar, "Sort: Recent", M3E_BUTTON_TONAL);
    lv_obj_set_height(sort, 40);
    lv_obj_add_event_cb(sort, view_toggle, LV_EVENT_CLICKED, NULL);

    lv_obj_t *grid = lv_obj_create(root);
    lv_obj_set_scrollable(grid, false);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_transparent(grid);
    ps_ui_pad(grid, 0, m3e_space(2), m3e_space(2));

    if (m->file_count == 0 && m->generation != 0) {
        ps_ui_label(grid, "No G-code files discovered", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        return root;
    }
    uint8_t count = m->file_count ? m->file_count : 4;
    for (uint8_t i = 0; i < count && i < PS_UI_FILES_MAX; i++) {
        const char *name = m->file_count ? m->files[i].name : "model_part.gcode";
        uint32_t minutes = m->file_count ? m->files[i].minutes : 95;
        ps_card_parts card = ps_ui_card(grid, NULL, M3E_CARD_STANDARD);
        lv_obj_set_size(card.card, LV_PCT(48), LV_PCT(46));
        lv_obj_t *fname = ps_ui_label(card.body, name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_label_set_long_mode(fname, LV_LABEL_LONG_CLIP);
        lv_obj_set_width(fname, LV_PCT(100));
        char meta[64];
        snprintf(meta, sizeof(meta), "%uh %02um - %.0f g", minutes / 60, minutes % 60,
                 m->file_count ? m->files[i].grams : 120.0f);
        lv_obj_t *sub = ps_ui_label(card.body, meta, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(sub, LV_PCT(100));
        if (ps_breakpoint_compact(ctx->bp)) {
            lv_obj_set_hidden(card.footer, true);
            lv_obj_add_event_cb(card.card, file_selected, LV_EVENT_CLICKED, (void *)name);
        } else {
            lv_obj_t *print = m3e_button_create(card.footer, "Print", M3E_BUTTON_TONAL);
            lv_obj_set_width(print, LV_PCT(100));
            lv_obj_set_height(print, 44);
            lv_obj_add_event_cb(print, file_selected, LV_EVENT_CLICKED, (void *)name);
        }
    }
    return root;
}

static void pause_pressed(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    (void)e;
    if (model != NULL && model->snap.state == PS_PRINT_PAUSED) {
        (void)ps_ui_intent_submit(ps_intent_print(PS_INTENT_PRINT_RESUME));
    } else {
        (void)ps_ui_intent_submit(ps_intent_print(PS_INTENT_PRINT_PAUSE));
    }
}

static void cancel_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_print(PS_INTENT_PRINT_CANCEL));
}

static void tune_pressed(lv_event_t *e) {
    uintptr_t code = (uintptr_t)lv_event_get_user_data(e);
    ps_intent_kind kind = (ps_intent_kind)(code >> 1);
    const ps_ui_model *model = ps_ui_model_get();
    int percent = 100;
    if (model != NULL) {
        percent = kind == PS_INTENT_TUNE_SPEED ? (int)(model->snap.speed_factor * 100.0f)
                                               : (int)(model->snap.flow_factor * 100.0f);
    }
    percent += (code & 1u) != 0 ? 5 : -5;
    if (percent < 1) {
        percent = 1;
    } else if (percent > (int)PS_INTENT_MAX_PERCENT) {
        percent = (int)PS_INTENT_MAX_PERCENT;
    }
    (void)ps_ui_intent_submit(kind == PS_INTENT_TUNE_SPEED ? ps_intent_tune_speed((uint8_t)percent)
                                                           : ps_intent_tune_flow((uint8_t)percent));
}

static void zoffset_pressed(lv_event_t *e) {
    intptr_t direction = (intptr_t)lv_event_get_user_data(e);
    (void)ps_ui_intent_submit(ps_intent_zoffset(direction > 0 ? 0.01f : -0.01f));
}

static void control_row(lv_obj_t *parent, const char *label, lv_subject_t *subject, const char *fmt,
                        ps_intent_kind kind) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, 4);
    lv_obj_t *text = ps_ui_label(row, label, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(text, LV_PCT(30));
    lv_label_set_long_mode(text, LV_LABEL_LONG_CLIP);
    lv_obj_t *minus = m3e_button_create(row, "-", M3E_BUTTON_OUTLINED);
    ps_ui_compact_button(minus, 44);
    lv_obj_t *value = ps_ui_bind_int(row, subject, fmt, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(value, 56);
    ps_ui_text_center(value);
    lv_obj_t *plus = m3e_button_create(row, "+", M3E_BUTTON_OUTLINED);
    ps_ui_compact_button(plus, 44);
    lv_obj_add_event_cb(minus, tune_pressed, LV_EVENT_CLICKED, (void *)((uintptr_t)kind << 1));
    lv_obj_add_event_cb(plus, tune_pressed, LV_EVENT_CLICKED,
                        (void *)(((uintptr_t)kind << 1) | 1u));
}

static lv_obj_t *active_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    bool compact = ps_breakpoint_compact(ctx->bp);
    lv_obj_t *root = ps_ui_row(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));

    ps_card_parts job = ps_ui_card(root, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(job.card, LV_PCT(compact ? 58 : 62));
    lv_obj_set_height(job.card, LV_PCT(100));
    ps_ui_card_fill(&job);

    lv_obj_t *head = ps_ui_row(job.body);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *name = ps_ui_bind_str(head, ps_subj_filename, M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(name, LV_LABEL_LONG_CLIP);
    lv_obj_set_flex_grow(name, 1);
    lv_obj_t *badge = ps_ui_chip(head, "PRINTING", M3E_ROLE_SUCCESS, M3E_ROLE_ON_SUCCESS);
    (void)badge;

    lv_obj_t *ring = m3e_ring_create(job.body, compact ? 118 : 150);
    lv_obj_set_align(ring, LV_ALIGN_CENTER);
    m3e_ring_bind_value(ring, ps_subj_progress);

    lv_obj_t *layer_row = ps_ui_row(job.body);
    lv_obj_set_width(layer_row, LV_PCT(100));
    lv_obj_set_flex_align(layer_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_bind_int(layer_row, ps_subj_layer, "Layer %d", M3E_TEXT_LABEL,
                   M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_bind_int(layer_row, ps_subj_layers, "/ %d", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *eta = ps_ui_bind_int(job.body, ps_subj_eta_min, "ETA %d min", M3E_TEXT_LABEL,
                                   M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(eta, LV_PCT(100));
    ps_ui_text_center(eta);

    lv_obj_t *actions = ps_ui_row(job.footer);
    lv_obj_set_width(actions, LV_PCT(100));
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *pause = m3e_button_create(actions, "Pause", M3E_BUTTON_TONAL);
    lv_obj_t *cancel = m3e_button_create(actions, "Cancel", M3E_BUTTON_OUTLINED);
    lv_obj_set_size(pause, LV_PCT(48), 52);
    lv_obj_set_size(cancel, LV_PCT(48), 52);
    lv_obj_add_event_cb(pause, pause_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(cancel, cancel_pressed, LV_EVENT_CLICKED, NULL);

    lv_obj_t *side = ps_ui_col(root);
    lv_obj_set_flex_grow(side, 1);
    lv_obj_set_height(side, LV_PCT(100));
    ps_ui_pad(side, 0, m3e_space(2), 0);

    ps_card_parts temps = ps_ui_card(side, "Thermals", M3E_CARD_STANDARD);
    lv_obj_set_width(temps.card, LV_PCT(100));
    lv_obj_set_height(temps.card, 108);
    lv_obj_t *chips = ps_ui_row(temps.body);
    lv_obj_set_width(chips, LV_PCT(100));
    ps_ui_pad(chips, 0, 0, m3e_space(1));
    temp_chip(chips, ps_subj_hotend, "Nozzle %d");
    temp_chip(chips, ps_subj_bed, "Bed %d");
    if (ctx->bp == PS_BP_LARGE)
        temp_chip(chips, ps_subj_chamber, "Chm %d");

    ps_card_parts ctrl = ps_ui_card(side, "Live Tune", M3E_CARD_STANDARD);
    lv_obj_set_width(ctrl.card, LV_PCT(100));
    lv_obj_set_flex_grow(ctrl.card, 1);
    ps_ui_card_fill(&ctrl);
    ps_ui_pad(ctrl.body, 0, 6, 0);
    control_row(ctrl.body, "Speed", ps_subj_speed, "%d%%", PS_INTENT_TUNE_SPEED);
    control_row(ctrl.body, "Flow", ps_subj_flow, "%d%%", PS_INTENT_TUNE_FLOW);
    lv_obj_t *zrow = ps_ui_row(ctrl.body);
    lv_obj_set_width(zrow, LV_PCT(100));
    ps_ui_pad(zrow, 0, 0, 4);
    lv_obj_t *zlabel = ps_ui_label(zrow, "Z-Offset", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(zlabel, LV_PCT(30));
    lv_label_set_long_mode(zlabel, LV_LABEL_LONG_CLIP);
    lv_obj_t *zminus = m3e_button_create(zrow, "-", M3E_BUTTON_OUTLINED);
    ps_ui_compact_button(zminus, 44);
    lv_obj_t *zval = ps_ui_bind_str(zrow, ps_subj_zoffset, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(zval, 56);
    ps_ui_text_center(zval);
    lv_obj_t *zplus = m3e_button_create(zrow, "+", M3E_BUTTON_OUTLINED);
    ps_ui_compact_button(zplus, 44);
    lv_obj_add_event_cb(zminus, zoffset_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
    lv_obj_add_event_cb(zplus, zoffset_pressed, LV_EVENT_CLICKED, (void *)(intptr_t)1);
    lv_obj_t *tail = ps_ui_row(ctrl.footer);
    lv_obj_set_width(tail, LV_PCT(100));
    lv_obj_t *exclude = m3e_button_create(tail, "Exclude", M3E_BUTTON_TONAL);
    lv_obj_t *lock = m3e_button_create(tail, "Lock", M3E_BUTTON_TONAL);
    lv_obj_set_flex_grow(exclude, 1);
    lv_obj_set_flex_grow(lock, 1);
    lv_obj_add_event_cb(exclude, view_toggle, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(lock, view_toggle, LV_EVENT_CLICKED, NULL);
    return root;
}

lv_obj_t *ps_screen_print(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_print_state state = ctx->model->snap.state;
    bool active = state == PS_PRINT_PRINTING || state == PS_PRINT_PAUSED;
    return active ? active_page(parent, ctx) : files_page(parent, ctx);
}
