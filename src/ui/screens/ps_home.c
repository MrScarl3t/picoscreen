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

#define PS_HOME_TREND 30

/* Real accumulated samples: the graph must never draw invented curves. */
static int32_t s_trend[3][PS_HOME_TREND];
static bool s_trend_ready;

static void move_pressed(lv_event_t *e) {
    ps_modal_motion(ps_ui_layer(), lv_event_get_user_data(e));
}

static void preheat_pressed(lv_event_t *e) {
    ps_modal_preheat(ps_ui_layer(), lv_event_get_user_data(e));
}

static void camera_pressed(lv_event_t *e) {
    (void)e;
    ps_toast(ps_ui_layer(), "No camera stream configured for this host");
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

static lv_obj_t *action_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *data) {
    lv_obj_t *btn = m3e_button_create(parent, text, M3E_BUTTON_TONAL);
    lv_obj_set_width(btn, LV_PCT(100));
    lv_obj_set_height(btn, 34);
    ps_ui_dense(btn);
    ps_ui_button_fit(btn);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, data);
    return btn;
}

static void quick_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card =
        ps_ui_card(parent, ps_breakpoint_compact(ctx->bp) ? NULL : "Actions", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_space(2), m3e_space(1), 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    bool compact = ps_breakpoint_compact(ctx->bp);
    bool camera = (ctx->model->caps.flags & PS_CAP_CAMERA) &&
                  ps_ui_module_enabled(ctx->model, PS_MODULE_CAMERA);
    int32_t height = compact ? 30 : 34;
    if (compact && camera) {
        /* Keep the camera icon beside Move / Home so three rows still fit. */
        lv_obj_t *row = ps_ui_row(card.body);
        lv_obj_set_width(row, LV_PCT(100));
        ps_ui_pad(row, 0, 0, m3e_space(1));
        lv_obj_t *home = action_button(row, LV_SYMBOL_HOME "  Move", move_pressed, (void *)ctx);
        lv_obj_set_flex_grow(home, 1);
        lv_obj_set_height(home, height);
        lv_obj_t *cam = m3e_button_create(row, LV_SYMBOL_VIDEO, M3E_BUTTON_TONAL);
        lv_obj_set_size(cam, 34, height);
        ps_ui_dense(cam);
        lv_obj_add_event_cb(cam, camera_pressed, LV_EVENT_CLICKED, NULL);
    } else {
        lv_obj_t *home =
            action_button(card.body, LV_SYMBOL_HOME "  Move / Home", move_pressed, (void *)ctx);
        lv_obj_set_height(home, height);
        if (camera) {
            lv_obj_t *btn =
                action_button(card.body, LV_SYMBOL_VIDEO "  Camera", camera_pressed, NULL);
            lv_obj_set_height(btn, height);
        }
    }
    lv_obj_t *preheat = action_button(card.body, "Preheat", preheat_pressed, (void *)ctx);
    lv_obj_set_height(preheat, height);
}

static void library_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card(parent, "Library", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    ps_ui_card_fill(&card);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_min_height(row, 44);
    ps_ui_pad(row, 0, 0, m3e_space(2));
    const char *thumb_key = ctx->model->file_count > 0 ? ctx->model->files[0].thumbnail : NULL;
    if (thumb_key == NULL || thumb_key[0] == '\0')
        thumb_key = ctx->model->snap.filename;
    ps_ui_thumb(row, thumb_key, 44);

    lv_obj_t *info = ps_ui_col(row);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_width(info, 0);
    lv_obj_t *name = ps_ui_bind_str(info, ps_subj_filename, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_fit(name);

    char meta[96];
    if (!ps_ui_queue_available(ctx->model))
        snprintf(meta, sizeof(meta), "Queue module disabled");
    else if (ctx->model->queue_count > 0)
        snprintf(meta, sizeof(meta), "%u queued - next %s", (unsigned)ctx->model->queue_count,
                 ctx->model->queue[0].name);
    else
        snprintf(meta, sizeof(meta), "Queue empty");
    lv_obj_t *sub = ps_ui_caption(info, meta, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(sub);

    lv_obj_t *actions = ps_ui_col(card.footer);
    lv_obj_set_width(actions, LV_PCT(100));
    ps_ui_pad(actions, 0, 0, 0);
    lv_obj_t *browse = action_button(actions, "Print Files", browse_pressed, NULL);
    lv_obj_set_height(browse, 28);
    if (ctx->model->queue_count > 0 || ctx->model->file_count > 0) {
        lv_obj_t *next = action_button(actions, "Reprint Last", start_next_pressed, (void *)ctx);
        lv_obj_set_height(next, 28);
    }
}

static void push_trend(void) {
    if (!s_trend_ready) {
        memset(s_trend, 0, sizeof(s_trend));
        s_trend_ready = true;
    }
    for (int s = 0; s < 3; s++) {
        memmove(&s_trend[s][0], &s_trend[s][1], sizeof(s_trend[s][0]) * (PS_HOME_TREND - 1));
        s_trend[s][PS_HOME_TREND - 1] = 0;
    }
}

static void trend_push_value(int series, int32_t value) {
    s_trend[series][PS_HOME_TREND - 1] = value;
}

static lv_obj_t *legend_chip(lv_obj_t *parent, m3e_role_t role, lv_subject_t *subject,
                             const char *fmt) {
    /* ps_ui_chip is a label, so the series colour lives in the text itself. */
    lv_obj_t *chip = ps_ui_chip(parent, "", M3E_ROLE_SURFACE_CONTAINER_HIGH, role);
    lv_label_bind_text(chip, subject, fmt);
    return chip;
}

static void graph_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card(parent, "Temperature", M3E_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_flex_grow(card.card, 1);
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_space(2), m3e_space(1), 0);

    lv_obj_t *chips = ps_ui_row(card.body);
    lv_obj_set_width(chips, LV_PCT(100));
    ps_ui_pad(chips, 0, 0, m3e_space(1));
    lv_obj_t *t0 = legend_chip(chips, M3E_ROLE_ERROR, ps_subj_hotend, "%d C");
    lv_obj_t *bed = legend_chip(chips, M3E_ROLE_PRIMARY, ps_subj_bed, "%d C");
    lv_obj_t *chm = NULL;
    if (ctx->model->caps.flags & PS_CAP_CHAMBER)
        chm = legend_chip(chips, M3E_ROLE_TERTIARY, ps_subj_chamber, "%d C");
    (void)t0;
    (void)bed;

    lv_obj_t *graph = m3e_temp_graph_create(card.body, 0, 280);
    lv_obj_set_width(graph, LV_PCT(100));
    lv_obj_set_flex_grow(graph, 1);
    m3e_graph_series_t *st0 = m3e_graph_add_series(graph, M3E_ROLE_ERROR);
    m3e_graph_series_t *sbed = m3e_graph_add_series(graph, M3E_ROLE_PRIMARY);
    m3e_graph_series_t *schm = m3e_graph_add_series(graph, M3E_ROLE_TERTIARY);

    push_trend();
    trend_push_value(0, (int32_t)ctx->model->snap.hotend.current_c);
    trend_push_value(1, (int32_t)ctx->model->snap.bed.current_c);
    trend_push_value(2, (int32_t)ctx->model->snap.chamber.current_c);
    for (int i = 0; i < PS_HOME_TREND; i++) {
        m3e_graph_push_series(st0, s_trend[0][i]);
        m3e_graph_push_series(sbed, s_trend[1][i]);
        if (chm)
            m3e_graph_push_series(schm, s_trend[2][i]);
    }
}

static void portrait_stack(lv_obj_t *root, const ps_ui_ctx *ctx) {
    quick_card(root, ctx);
    graph_card(root, ctx);
    ps_home_tiles(root, ctx);
}

lv_obj_t *ps_screen_home(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    bool portrait = ctx->bp == PS_BP_PORTRAIT || ctx->bp == PS_BP_TINY;
    bool compact = ps_breakpoint_compact(ctx->bp);
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(2), 0);

    if (portrait) {
        portrait_stack(root, ctx);
        return root;
    }

    /* Reference layout: actions + graph on top, library + 4x2 tiles below. */
    lv_obj_t *top = ps_ui_row(root);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_height(top, LV_PCT(42));
    ps_ui_pad(top, 0, 0, m3e_space(2));

    lv_obj_t *quick = ps_ui_col(top);
    lv_obj_set_width(quick, compact ? LV_PCT(34) : LV_PCT(28));
    lv_obj_set_height(quick, LV_PCT(100));
    quick_card(quick, ctx);

    lv_obj_t *graph = ps_ui_col(top);
    lv_obj_set_flex_grow(graph, 1);
    lv_obj_set_width(graph, 0);
    lv_obj_set_height(graph, LV_PCT(100));
    graph_card(graph, ctx);

    lv_obj_t *bottom = ps_ui_row(root);
    lv_obj_set_width(bottom, LV_PCT(100));
    lv_obj_set_flex_grow(bottom, 1);
    ps_ui_pad(bottom, 0, 0, m3e_space(2));

    lv_obj_t *library = ps_ui_col(bottom);
    lv_obj_set_width(library, compact ? LV_PCT(34) : LV_PCT(28));
    lv_obj_set_height(library, LV_PCT(100));
    library_card(library, ctx);

    ps_home_tiles(bottom, ctx);
    return root;
}
