/*
 * Purpose: Home temperature graph card: legend pills, retained-history chart, labels.
 * Ownership: Creates children under the caller's parent; state freed with the chart.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; a 1 s timer refreshes the series from ps_ui.c.
 * Related: ui/screens/ps_home.c, ui/ps_ui.h, libs/m3e/m3e_viz.h
 */
#include "ui/screens/ps_home_graph.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

/* Reference series palette (the single allowed hex exception in screens). */
#define SERIES_T0 0xEF4444u
#define SERIES_BED 0x38BDF8u
#define SERIES_CHM 0xA78BFAu
#define SERIES_MCU 0x34D399u
#define SERIES_HOST 0x94A3B8u

#define GRAPH_MAX_SERIES 5
#define GRAPH_POINTS 30

typedef struct graph_pill {
    lv_obj_t *box;
    lv_obj_t *label;
    m3e_graph_series_t *push;
    lv_chart_series_t *series;
    bool on;
    int index;
} graph_pill;

typedef struct graph_state {
    lv_obj_t *chart;
    graph_pill pills[GRAPH_MAX_SERIES];
    int count;
    lv_timer_t *timer;
} graph_state;

static void pill_paint(graph_state *st, int index) {
    graph_pill *p = &st->pills[index];
    if (p->label)
        m3e_style_apply_fg(p->label, p->on ? M3E_ROLE_ON_SURFACE : M3E_ROLE_ON_SURFACE_VARIANT);
    if (p->series)
        lv_chart_hide_series(st->chart, p->series, !p->on);
}

static void pill_clicked(lv_event_t *e) {
    graph_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    lv_obj_t *box = lv_event_get_current_target(e);
    for (int i = 0; i < st->count; i++) {
        if (st->pills[i].box != box)
            continue;
        st->pills[i].on = !st->pills[i].on;
        pill_paint(st, i);
        return;
    }
}

static lv_obj_t *add_pill(lv_obj_t *row, graph_state *st, int index, const char *text, uint32_t rgb,
                          lv_subject_t *subject, const char *fmt) {
    lv_obj_t *box = ps_ui_row(row);
    lv_obj_set_height(box, 14);
    ps_ui_transparent(box);
    (void)ps_ui_color_swatch(box, rgb, 6);
    lv_obj_t *label = ps_ui_label(box, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_10);
    if (subject)
        lv_label_bind_text(label, subject, fmt);
    lv_obj_add_event_cb(box, pill_clicked, LV_EVENT_CLICKED, st);
    st->pills[index].box = box;
    st->pills[index].label = label;
    st->pills[index].on = true;
    st->pills[index].index = index;
    return box;
}

static void push_history(graph_state *st) {
    ps_temp_sample_t samples[PS_UI_TEMP_HISTORY_MAX];
    size_t count = ps_ui_temp_history(samples, PS_UI_TEMP_HISTORY_MAX);
    if (count == 0)
        return;

    size_t first = count > GRAPH_POINTS ? count - GRAPH_POINTS : 0;
    for (size_t i = first; i < count; i++) {
        m3e_temp_graph_push(st->chart, (int32_t)samples[i].hotend_c);
        if (st->count > 1 && st->pills[1].push)
            m3e_graph_push_series(st->pills[1].push, (int32_t)samples[i].bed_c);
        if (st->count > 2 && st->pills[2].push)
            m3e_graph_push_series(st->pills[2].push, (int32_t)samples[i].chamber_c);
    }
}

static void graph_tick(lv_timer_t *timer) {
    graph_state *st = timer ? lv_timer_get_user_data(timer) : NULL;
    const ps_ui_model *model = ps_ui_model_get();
    if (st && model)
        push_history(st);
}

static void graph_delete(lv_event_t *e) {
    graph_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    if (st->timer)
        lv_timer_delete(st->timer);
    lv_free(st);
}

lv_obj_t *ps_home_graph_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, 3, 2, 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    graph_state *st = lv_malloc(sizeof(*st));
    if (!st)
        return card.card;
    memset(st, 0, sizeof(*st));
    lv_obj_set_user_data(card.card, st);
    lv_obj_add_event_cb(card.card, graph_delete, LV_EVENT_DELETE, st);

    lv_obj_t *legend = ps_ui_row(card.body);
    lv_obj_set_width(legend, LV_PCT(100));
    lv_obj_set_height(legend, 18);
    ps_ui_pad(legend, 0, 0, 2);

    lv_display_t *disp = lv_display_get_default();
    bool tall = lv_display_get_horizontal_resolution(disp) >= 600 &&
                lv_display_get_vertical_resolution(disp) >= 600;
    lv_obj_t *chart = m3e_temp_graph_create(card.body, 20, 230);
    lv_obj_set_width(chart, LV_PCT(100));
    if (tall) {
        lv_obj_set_height(chart, 0);
        lv_obj_set_flex_grow(chart, 1);
    } else
        lv_obj_set_height(chart, LV_PCT(70));
    ps_ui_min_height(chart, 24);
    st->chart = chart;

    m3e_temp_graph_set_range(chart, 20, 230);
    lv_chart_series_t *t0 = lv_chart_get_series_next(chart, NULL);
    st->pills[0].series = t0;
    if (t0)
        lv_chart_set_series_color(chart, t0, lv_color_hex(SERIES_T0));
    m3e_graph_series_t *bed = m3e_graph_add_series_rgb(chart, SERIES_BED);
    st->pills[1].push = bed;
    st->pills[1].series = lv_chart_get_series_next(chart, t0);
    if (ctx->model->caps.flags & PS_CAP_CHAMBER) {
        m3e_graph_series_t *chm = m3e_graph_add_series_rgb(chart, SERIES_CHM);
        st->pills[2].push = chm;
        st->pills[2].series = lv_chart_get_series_next(chart, st->pills[1].series);
        st->count = 3;
    } else {
        st->count = 2;
    }

    add_pill(legend, st, 0, "T0", SERIES_T0, ps_subj_hotend, "T0 %d°");
    add_pill(legend, st, 1, "Bed", SERIES_BED, ps_subj_bed, "Bed %d°");
    if (st->count > 2)
        add_pill(legend, st, 2, "Chm", SERIES_CHM, ps_subj_chamber, "Chm %d°");
    if (lv_display_get_horizontal_resolution(disp) >= 600 &&
        lv_display_get_vertical_resolution(disp) >= 600) {
        add_pill(legend, st, 3, "MCU --", SERIES_MCU, NULL, NULL);
        add_pill(legend, st, 4, "Host --", SERIES_HOST, NULL, NULL);
        st->count = 5;
    }

    const ps_ui_model *model = ps_ui_model_get();
    if (model)
        push_history(st);
    for (int i = 0; i < st->count; i++)
        pill_paint(st, i);
    st->timer = lv_timer_create(graph_tick, 1000, st);
    return card.card;
}
