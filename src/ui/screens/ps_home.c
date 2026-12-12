/*
 * Purpose: Composes the Home screen: quick actions, library, temperature graph, tile grid.
 * Ownership: Creates widgets under the shell content parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Objects belong to the LVGL tree; values bind to global subjects.
 * Related: ui/ps_ui.h, ui/ps_home_tiles.c, libs/m3e
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

void ps_home_tiles(lv_obj_t *parent, const ps_ui_ctx *ctx);

static void move_pressed(lv_event_t *e) {
    ps_modal_motion(ps_ui_layer(), lv_event_get_user_data(e));
}

static void preheat_pressed(lv_event_t *e) {
    ps_modal_preheat(ps_ui_layer(), lv_event_get_user_data(e));
}

static void camera_pressed(lv_event_t *e) {
    (void)e;
    ps_toast(ps_ui_layer(), "Camera stream is not part of the eco tier");
}

static void quick_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    bool compact = ps_breakpoint_compact(ctx->bp);
    ps_card_parts card = ps_ui_card(parent, compact ? NULL : "Quick Actions", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, compact ? 60 : (ctx->bp == PS_BP_PORTRAIT ? 150 : 182));
    if (compact)
        ps_ui_pad(card.card, 6, 4, 4);
    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *move = m3e_button_create(row, "Move", M3E_BUTTON_TONAL);
    lv_obj_t *preheat = m3e_button_create(row, "Preheat", M3E_BUTTON_TONAL);
    lv_obj_set_flex_grow(move, 1);
    lv_obj_set_flex_grow(preheat, 1);
    ps_ui_dense(move);
    ps_ui_dense(preheat);
    lv_obj_set_height(move, ps_breakpoint_compact(ctx->bp) ? 34 : 50);
    lv_obj_set_height(preheat, ps_breakpoint_compact(ctx->bp) ? 34 : 50);
    ps_ui_button_fit(move);
    ps_ui_button_fit(preheat);
    lv_obj_add_event_cb(move, move_pressed, LV_EVENT_CLICKED, (void *)ctx);
    lv_obj_add_event_cb(preheat, preheat_pressed, LV_EVENT_CLICKED, (void *)ctx);

    if ((ctx->model->caps.flags & PS_CAP_CAMERA) && !ps_breakpoint_compact(ctx->bp) &&
        ps_ui_module_enabled(ctx->model, PS_MODULE_CAMERA)) {
        lv_obj_t *camera = m3e_button_create(card.footer, "Camera", M3E_BUTTON_TONAL);
        lv_obj_set_width(camera, LV_PCT(100));
        ps_ui_dense(camera);
        lv_obj_set_height(camera, 44);
        ps_ui_button_fit(camera);
        lv_obj_add_event_cb(camera, camera_pressed, LV_EVENT_CLICKED, NULL);
    }
}

static void browse_pressed(lv_event_t *e) {
    (void)e;
    ps_ui_show_screen(1);
}

static void start_next_pressed(lv_event_t *e) {
    const ps_ui_ctx *ctx = lv_event_get_user_data(e);
    const char *name = NULL;
    if (ctx->model->queue_count > 0)
        name = ctx->model->queue[0].name;
    else if (ctx->model->file_count > 0)
        name = ctx->model->files[0].name;
    else
        name = ctx->model->snap.filename;
    if (name[0] == '\0') {
        ps_shell_banner("No file selected to print", true);
        return;
    }
    (void)ps_ui_intent_submit(ps_intent_print_start(name));
}

static void library_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card(parent, "Print Library", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    ps_ui_card_fill(&card);

    lv_obj_set_flex_grow(card.body, 1);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    bool compact = ps_breakpoint_compact(ctx->bp);
    lv_obj_t *name =
        ps_ui_bind_str(card.body, ps_subj_filename, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_width(name, LV_PCT(100));

    if (compact) {
        lv_obj_set_hidden(card.footer, true);
        return;
    }
    char caption[128];
    if (!ps_ui_queue_available(ctx->model)) {
        snprintf(caption, sizeof(caption), "Files available - queue module disabled");
    } else if (ctx->model->queue_count > 0) {
        uint32_t minutes = ctx->model->queue[0].minutes;
        snprintf(caption, sizeof(caption), "Queue - %u jobs - up next %uh %02um",
                 (unsigned)ctx->model->queue_count, minutes / 60, minutes % 60);
    } else {
        snprintf(caption, sizeof(caption), "Queue is empty - pick a file to print");
    }
    lv_obj_t *sub = ps_ui_label(card.body, caption, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);
    lv_obj_set_width(sub, LV_PCT(100));

    lv_obj_t *row = ps_ui_row(card.footer);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *browse = m3e_button_create(row, "Browse", M3E_BUTTON_TONAL);
    lv_obj_set_flex_grow(browse, 1);
    ps_ui_dense(browse);
    lv_obj_set_height(browse, 44);
    lv_obj_add_event_cb(browse, browse_pressed, LV_EVENT_CLICKED, NULL);
    if (ps_ui_queue_available(ctx->model) && ctx->model->queue_count > 0) {
        lv_obj_t *next = m3e_button_create(row, "Start Next", M3E_BUTTON_FILLED);
        lv_obj_set_flex_grow(next, 1);
        ps_ui_dense(next);
        lv_obj_set_height(next, 44);
        lv_obj_add_event_cb(next, start_next_pressed, LV_EVENT_CLICKED, (void *)ctx);
    }
}

static lv_obj_t *temp_chip(lv_obj_t *parent, lv_subject_t *subject, const char *fmt) {
    lv_obj_t *chip = ps_ui_chip(parent, "", M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_ROLE_ON_SURFACE);
    lv_label_bind_text(chip, subject, fmt);
    return chip;
}

static lv_obj_t *legend(lv_obj_t *parent, m3e_role_t role, const char *text) {
    lv_obj_t *row = ps_ui_row(parent);
    ps_ui_dot(row, role, 8);
    ps_ui_label(row, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    return row;
}

static void graph_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    bool compact = ps_breakpoint_compact(ctx->bp);
    ps_card_parts card = ps_ui_card(parent, compact ? NULL : "Temperature", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    if (compact)
        ps_ui_pad(card.card, 6, 4, 4);
    int32_t h = LV_PCT(43);
    if (ctx->bp == PS_BP_COMPACT)
        lv_obj_set_height(card.card, 88);
    else if (ctx->bp == PS_BP_PORTRAIT || ctx->bp == PS_BP_TINY)
        h = LV_PCT(20);
    if (ctx->bp != PS_BP_COMPACT)
        lv_obj_set_height(card.card, h);
    ps_ui_card_fill(&card);

    lv_obj_t *chips = ps_ui_row(card.body);
    lv_obj_set_width(chips, LV_PCT(100));
    ps_ui_pad(chips, 0, 0, m3e_space(2));
    legend(chips, M3E_ROLE_ERROR, "T0");
    legend(chips, M3E_ROLE_PRIMARY, "Bed");
    if (ctx->model->caps.flags & PS_CAP_CHAMBER)
        legend(chips, M3E_ROLE_TERTIARY, "Chm");

    lv_obj_t *graph = m3e_temp_graph_create(card.body, 0, 280);
    lv_obj_set_width(graph, LV_PCT(100));
    lv_obj_set_flex_grow(graph, 1);
    m3e_graph_series_t *t0 = m3e_graph_add_series(graph, M3E_ROLE_ERROR);
    m3e_graph_series_t *bed = m3e_graph_add_series(graph, M3E_ROLE_PRIMARY);
    m3e_graph_series_t *chm = m3e_graph_add_series(graph, M3E_ROLE_TERTIARY);
    int32_t base = (int32_t)(ctx->model->snap.hotend.current_c);
    for (int i = 0; i < 30; i++) {
        int32_t wave = (i % 6) - 3;
        m3e_graph_push_series(t0, base + wave);
        m3e_graph_push_series(bed, (int32_t)ctx->model->snap.bed.current_c + wave / 2);
        m3e_graph_push_series(chm, (int32_t)ctx->model->snap.chamber.current_c + wave / 3);
    }
}

lv_obj_t *ps_screen_home(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    bool compact = ps_breakpoint_compact(ctx->bp);
    bool stack = ctx->bp == PS_BP_PORTRAIT || ctx->bp == PS_BP_TINY || ctx->bp == PS_BP_COMPACT;
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(2), 0);

    if (stack) {
        if (compact) {
            lv_obj_set_height(root, LV_SIZE_CONTENT);
            lv_obj_set_scrollable(root, false);
        }
        quick_card(root, ctx);
        if (compact) {
            lv_obj_t *chips = ps_ui_row(root);
            lv_obj_set_width(chips, LV_PCT(100));
            ps_ui_pad(chips, 0, 0, m3e_space(1));
            temp_chip(chips, ps_subj_hotend, "T0 %d C");
            temp_chip(chips, ps_subj_bed, "Bed %d C");
            if (ctx->model->caps.flags & PS_CAP_CHAMBER)
                temp_chip(chips, ps_subj_chamber, "Chm %d C");
        } else {
            graph_card(root, ctx);
        }
        ps_home_tiles(root, ctx);
        if (!compact) {
            ps_card_parts lib = ps_ui_card(root, NULL, M3E_CARD_STANDARD);
            lv_obj_set_width(lib.card, LV_PCT(100));
            lv_obj_set_height(lib.card, 76);
            ps_ui_pad(lib.card, m3e_space(2), 0, 0);
            lv_obj_t *row = ps_ui_row(lib.body);
            lv_obj_set_width(row, LV_PCT(100));
            lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_t *name =
                ps_ui_bind_str(row, ps_subj_filename, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
            lv_label_set_long_mode(name, LV_LABEL_LONG_CLIP);
            lv_obj_set_width(name, LV_PCT(44));
            lv_obj_t *queue = m3e_button_create(row, "Queue", M3E_BUTTON_TONAL);
            lv_obj_set_flex_grow(queue, 1);
            ps_ui_dense(queue);
            lv_obj_add_event_cb(queue, browse_pressed, LV_EVENT_CLICKED, NULL);
            if (ps_ui_queue_available(ctx->model) && ctx->model->queue_count > 0) {
                lv_obj_t *next = m3e_button_create(row, "Start Next", M3E_BUTTON_FILLED);
                lv_obj_set_flex_grow(next, 1);
                ps_ui_dense(next);
                lv_obj_add_event_cb(next, start_next_pressed, LV_EVENT_CLICKED, (void *)ctx);
            }
        }
        return root;
    }

    lv_obj_t *row = ps_ui_row(root);
    lv_obj_set_size(row, LV_PCT(100), 0);
    lv_obj_set_flex_grow(row, 1);

    lv_obj_t *left = ps_ui_col(row);
    lv_obj_set_size(left, compact ? LV_PCT(31) : LV_PCT(34), LV_PCT(100));
    ps_ui_pad(left, 0, m3e_space(2), 0);
    quick_card(left, ctx);
    library_card(left, ctx);

    lv_obj_t *right = ps_ui_col(row);
    lv_obj_set_flex_grow(right, 1);
    lv_obj_set_height(right, LV_PCT(100));
    lv_obj_set_width(right, 0);
    ps_ui_pad(right, 0, m3e_space(2), 0);
    graph_card(right, ctx);
    ps_home_tiles(right, ctx);
    return root;
}
