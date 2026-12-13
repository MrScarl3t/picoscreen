/*
 * Purpose: Home temperature graph card: per-series legend toggles, retained-history chart.
 * Ownership: Creates children under the caller's parent; state freed with the card.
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

#define GRAPH_MAX_SERIES 6
#define GRAPH_POINTS 30

typedef struct graph_state graph_state;
typedef struct series_spec series_spec;

typedef struct graph_pill {
    lv_obj_t *box;
    lv_obj_t *label;
    m3e_graph_series_t *series;
    const series_spec *spec;
    bool on;
} graph_pill;

struct graph_state {
    lv_obj_t *chart;
    graph_pill pills[GRAPH_MAX_SERIES];
    int count;
    int64_t last_ms;
    lv_timer_t *timer;
};

struct series_spec {
    m3e_series_t id;
    const char *name;
    const char *fmt;
    bool (*present)(const ps_ui_model *m);
    float (*sample)(const ps_temp_sample_t *s);
};

static bool any_model(const ps_ui_model *m) {
    return m != NULL;
}

static bool has_chamber(const ps_ui_model *m) {
    return m && (m->caps.flags & PS_CAP_CHAMBER) != 0;
}

/* No per-toolhead, MCU, or host temperature reaches the view model yet: keep those
 * slots absent so the legend never advertises a series it cannot draw. */
static bool no_source(const ps_ui_model *m) {
    (void)m;
    return false;
}

static float sample_hotend(const ps_temp_sample_t *s) {
    return s->hotend_c;
}

static float sample_bed(const ps_temp_sample_t *s) {
    return s->bed_c;
}

static float sample_chamber(const ps_temp_sample_t *s) {
    return s->chamber_c;
}

static float sample_none(const ps_temp_sample_t *s) {
    (void)s;
    return 0.0f;
}

static const series_spec SERIES[] = {
    {M3E_SERIES_T0, "T0", "T0 %d°", any_model, sample_hotend},
    {M3E_SERIES_T1, "T1", "T1 %d°", no_source, sample_none},
    {M3E_SERIES_BED, "Bed", "Bed %d°", any_model, sample_bed},
    {M3E_SERIES_CHAMBER, "Chm", "Chm %d°", has_chamber, sample_chamber},
    {M3E_SERIES_MCU, "MCU", "MCU %d°", no_source, sample_none},
    {M3E_SERIES_HOST, "Host", "Host %d°", no_source, sample_none},
};

static lv_subject_t *spec_subject(m3e_series_t id) {
    switch (id) {
    case M3E_SERIES_T0:
        return ps_subj_hotend;
    case M3E_SERIES_BED:
        return ps_subj_bed;
    case M3E_SERIES_CHAMBER:
        return ps_subj_chamber;
    default:
        return NULL;
    }
}

/* Legend item: plain dot + text. No capsule, no border in any state; only the
 * label colour changes. The dot keeps its series colour via the RGB swatch. */
static void pill_paint_label(graph_pill *p) {
    if (!p->label)
        return;
    lv_obj_remove_style(p->label, m3e_fg_style(M3E_ROLE_ON_SURFACE), 0);
    lv_obj_remove_style(p->label, m3e_fg_style(M3E_ROLE_ON_SURFACE_VARIANT), 0);
    m3e_style_apply_fg(p->label, p->on ? M3E_ROLE_ON_SURFACE : M3E_ROLE_ON_SURFACE_VARIANT);
}

static void series_visibility_cb(void *user, bool visible) {
    graph_pill *p = user;
    if (!p)
        return;
    p->on = visible;
    pill_paint_label(p);
}

static void pill_paint(graph_pill *p) {
    if (p->series)
        m3e_graph_set_series_visible(p->series, p->on);
    pill_paint_label(p);
}

static void pill_clicked(lv_event_t *e) {
    graph_pill *p = lv_event_get_user_data(e);
    if (!p)
        return;
    p->on = !p->on;
    pill_paint(p);
}

static void add_pill(lv_obj_t *row, graph_pill *p, const series_spec *spec) {
    uint32_t rgb = m3e_series_rgb(spec->id);
    lv_obj_t *box = ps_ui_row(row);
    lv_obj_set_height(box, 14);
    ps_ui_transparent(box);
    (void)ps_ui_color_swatch(box, rgb, 8);
    lv_obj_t *label = ps_ui_label(box, spec->name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_10);
    lv_subject_t *subject = spec_subject(spec->id);
    if (subject)
        lv_label_bind_text(label, subject, spec->fmt);
    lv_obj_add_event_cb(box, pill_clicked, LV_EVENT_CLICKED, p);
    p->box = box;
    p->label = label;
    p->spec = spec;
    p->on = true;
}

static void push_history(graph_state *st) {
    ps_temp_sample_t samples[PS_UI_TEMP_HISTORY_MAX];
    size_t count = ps_ui_temp_history(samples, PS_UI_TEMP_HISTORY_MAX);
    if (count == 0)
        return;

    size_t first = 0;
    if (st->last_ms == 0) {
        first = count > GRAPH_POINTS ? count - GRAPH_POINTS : 0;
    } else {
        while (first < count && samples[first].at_ms <= st->last_ms)
            first++;
    }
    if (first >= count)
        return;
    for (size_t i = first; i < count; i++) {
        for (int p = 0; p < st->count; p++) {
            const graph_pill *pill = &st->pills[p];
            if (!pill->series || !pill->spec->sample)
                continue;
            /* Hidden series keep accumulating so re-enabling shows continuity. */
            m3e_graph_push_series(pill->series, (int32_t)pill->spec->sample(&samples[i]));
        }
    }
    st->last_ms = samples[count - 1].at_ms;
}

static void graph_tick(lv_timer_t *timer) {
    graph_state *st = timer ? lv_timer_get_user_data(timer) : NULL;
    if (st)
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

    for (size_t i = 0; i < sizeof(SERIES) / sizeof(SERIES[0]); i++) {
        const series_spec *spec = &SERIES[i];
        if (!spec->present(ctx->model))
            continue;
        if (st->count >= GRAPH_MAX_SERIES)
            break;
        graph_pill *pill = &st->pills[st->count++];
        pill->series = m3e_graph_add_series_rgb(chart, m3e_series_rgb(spec->id));
        if (pill->series)
            m3e_graph_set_visible_cb(pill->series, series_visibility_cb, pill);
        add_pill(legend, pill, spec);
    }

    push_history(st);
    for (int i = 0; i < st->count; i++)
        pill_paint(&st->pills[i]);
    st->timer = lv_timer_create(graph_tick, 1000, st);
    return card.card;
}
