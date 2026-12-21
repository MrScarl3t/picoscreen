/*
 * Purpose: Home temperature graph card: per-series pill legend, retained-history chart.
 * Ownership: Creates children under the caller's parent; state freed with the card.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; ps_ui_apply() and a 1 s fallback timer refresh series.
 * Related: ui/screens/ps_home.c, ui/ps_ui.h, libs/m3e/m3e_viz.h
 */
#include "ui/screens/ps_home_graph.h"

#include <string.h>

#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

#define GRAPH_MAX_SERIES 5
#define GRAPH_POINTS 30

typedef struct series_spec series_spec;

typedef struct graph_pill {
    lv_obj_t *box;
    lv_obj_t *label;
    lv_obj_t *chart;
    m3e_graph_series_t *series;
    const series_spec *spec;
    bool on;
    float last_value;
    bool have_value;
} graph_pill;

typedef struct graph_state {
    lv_obj_t *chart;
    graph_pill pills[GRAPH_MAX_SERIES];
    int count;
    int64_t last_ms;
    lv_timer_t *timer;
    bool paused;
} graph_state;

/* Active Home graph so ps_ui_apply() can push new history samples immediately. */
static graph_state *s_active;
/* Display-dark pause state; new graph cards inherit it. */
static bool s_paused;

struct series_spec {
    m3e_series_t id;
    const char *name;
    bool (*present)(const ps_ui_model *m);
    float (*sample)(const ps_temp_sample_t *s);
};

static lv_subject_t *spec_subject(m3e_series_t id) {
    switch (id) {
    case M3E_SERIES_T0:
        return ps_subj_hotend;
    case M3E_SERIES_BED:
        return ps_subj_bed;
    case M3E_SERIES_MCU:
        return ps_subj_mcu_temp;
    case M3E_SERIES_HOST:
        return ps_subj_host_temp;
    case M3E_SERIES_CHAMBER:
        return ps_subj_chamber;
    default:
        return NULL;
    }
}

static bool always(const ps_ui_model *m) {
    (void)m;
    return true;
}

static bool has_chamber(const ps_ui_model *m) {
    return m && (m->caps.flags & PS_CAP_CHAMBER) != 0;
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

static float sample_mcu(const ps_temp_sample_t *s) {
    return s->mcu_c;
}

static float sample_host(const ps_temp_sample_t *s) {
    return s->host_c;
}

static const series_spec SERIES[] = {
    {M3E_SERIES_T0, "T0", always, sample_hotend},
    {M3E_SERIES_BED, "Bed", always, sample_bed},
    {M3E_SERIES_MCU, "MCU", always, sample_mcu},
    {M3E_SERIES_HOST, "Host", always, sample_host},
    {M3E_SERIES_CHAMBER, "Chm", has_chamber, sample_chamber},
};

/* MCU/host report -1 until the first poll; render that as "--". */
static void temp_paint(graph_pill *p, lv_obj_t *label, int value) {
    if (!p || !label)
        return;
    if (value < 0)
        lv_label_set_text_fmt(label, "%s --", p->spec->name);
    else
        lv_label_set_text_fmt(label, "%s %d°", p->spec->name, value);
}

static void temp_observer(lv_observer_t *observer, lv_subject_t *subject) {
    temp_paint(lv_observer_get_user_data(observer), lv_observer_get_target(observer),
               lv_subject_get_int(subject));
}

static void pill_clicked(lv_event_t *e) {
    graph_pill *p = lv_event_get_user_data(e);
    if (!p)
        return;
    p->on = !p->on;
    if (p->series)
        m3e_graph_set_series_visible(p->series, p->on);
    m3e_style_apply_fg(p->label, p->on ? M3E_ROLE_ON_SURFACE : M3E_ROLE_OUTLINE);
    /* Refit the axis immediately instead of waiting for the next sample. */
    m3e_temp_graph_set_auto(p->chart, true);
}

/* SURFACE_LOW capsule, 1 px OUTLINE_VARIANT, coloured dot + live temp text. */
static void add_pill(lv_obj_t *row, graph_pill *p, const series_spec *spec) {
    lv_obj_t *box = ps_ui_flat_box(row, m3e_scale_px(20), M3E_ROLE_SURFACE_LOW, true);
    lv_obj_t *label;
    lv_obj_t *dot;
    lv_obj_set_width(box, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(box, 0);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, m3e_space(1), 0, m3e_scale_px(3));
    ps_ui_pad_horizontal(box, m3e_scale_px(5));
    dot = ps_ui_color_swatch(box, m3e_series_rgb(spec->id), m3e_scale_px(6));
    lv_obj_set_clickable(dot, false);
    lv_obj_set_event_bubble(dot, true);
    label = ps_ui_label(box, spec->name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_10);
    ps_ui_single_line(label);
    lv_obj_set_clickable(label, false);
    lv_obj_set_event_bubble(label, true);
    p->box = box;
    p->label = label;
    p->spec = spec;
    p->on = true;
    lv_obj_add_event_cb(box, pill_clicked, LV_EVENT_CLICKED, p);
    {
        lv_subject_t *subject = spec_subject(spec->id);
        if (subject) {
            lv_subject_add_observer_obj(subject, temp_observer, label, p);
            temp_paint(p, label, lv_subject_get_int(subject));
        }
    }
}

static void push_history(graph_state *st) {
    ps_temp_sample_t samples[PS_UI_TEMP_HISTORY_MAX];
    size_t count = ps_ui_temp_history(samples, PS_UI_TEMP_HISTORY_MAX);
    size_t first = 0;
    if (count == 0)
        return;
    if (st->last_ms == 0)
        first = count > GRAPH_POINTS ? count - GRAPH_POINTS : 0;
    else {
        while (first < count && samples[first].at_ms <= st->last_ms)
            first++;
    }
    if (first >= count)
        return;
    bool changed = false;
    for (size_t i = first; i < count && !changed; i++) {
        for (int p = 0; p < st->count; p++) {
            const graph_pill *pill = &st->pills[p];
            if (!pill->series || !pill->spec->sample)
                continue;
            float value = pill->spec->sample(&samples[i]);
            if (value >= 0.0f && !(value == 0.0f && !pill->have_value) &&
                (!pill->have_value || (int32_t)value != (int32_t)pill->last_value))
                changed = true;
        }
    }
    if (changed) {
        for (size_t i = first; i < count; i++) {
            for (int p = 0; p < st->count; p++) {
                graph_pill *pill = &st->pills[p];
                if (!pill->series || !pill->spec->sample)
                    continue;
                float value = pill->spec->sample(&samples[i]);
                if (value < 0.0f || (value == 0.0f && !pill->have_value))
                    continue; /* Sensor absent: skip rather than plotting -1. */
                /* Hidden series keep accumulating so re-enabling shows continuity. */
                m3e_graph_push_series(pill->series, (int32_t)value);
                pill->last_value = value;
                pill->have_value = true;
            }
        }
    }
    st->last_ms = samples[count - 1].at_ms;
}

static void graph_tick(lv_timer_t *timer) {
    graph_state *st = timer ? lv_timer_get_user_data(timer) : NULL;
    if (st)
        push_history(st);
}
void ps_home_graph_set_paused(bool paused) {
    s_paused = paused;
    if (!s_active)
        return;
    s_active->paused = paused;
    if (!s_active->timer)
        return;
    if (paused)
        lv_timer_pause(s_active->timer);
    else
        lv_timer_resume(s_active->timer);
}
void ps_home_graph_tick(void) {
    if (s_active && !s_active->paused)
        push_history(s_active);
}

static void graph_delete(lv_event_t *e) {
    graph_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    if (s_active == st)
        s_active = NULL;
    if (st->timer)
        lv_timer_delete(st->timer);
    lv_free(st);
}

lv_obj_t *ps_home_graph_card(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    graph_state *st;
    lv_obj_t *legend;
    lv_obj_t *chart;

    lv_obj_set_size(card.card, LV_PCT(100), LV_PCT(100));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_scale_px(3), m3e_scale_px(2), 0);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    st = lv_malloc(sizeof(*st));
    if (!st)
        return card.card;
    memset(st, 0, sizeof(*st));
    st->paused = s_paused;
    if (lv_obj_add_event_cb(card.card, graph_delete, LV_EVENT_DELETE, st) == NULL) {
        lv_free(st);
        return card.card;
    }
    s_active = st;
    lv_obj_set_user_data(card.card, st);

    legend = ps_ui_row(card.body);
    lv_obj_set_width(legend, LV_PCT(100));
    lv_obj_set_height(legend, m3e_scale_px(20));
    ps_ui_pad(legend, 0, 0, m3e_scale_px(2));

    chart = m3e_temp_graph_create(card.body, 20, 230);
    lv_obj_set_width(chart, LV_PCT(100));
    lv_obj_set_height(chart, 0);
    lv_obj_set_flex_grow(chart, 1);
    ps_ui_min_height(chart, 24);
    m3e_temp_graph_set_auto(chart, true);
    st->chart = chart;

    for (size_t i = 0; i < sizeof(SERIES) / sizeof(SERIES[0]); i++) {
        const series_spec *spec = &SERIES[i];
        graph_pill *pill;
        if (!spec->present(ctx->model) || st->count >= GRAPH_MAX_SERIES)
            continue;
        pill = &st->pills[st->count++];
        pill->chart = chart;
        pill->series = m3e_graph_add_series_rgb(chart, m3e_series_rgb(spec->id));
        add_pill(legend, pill, spec);
    }

    if (!st->paused)
        push_history(st);
    st->timer = lv_timer_create(graph_tick, 1000, st);
    if (st->paused && st->timer)
        lv_timer_pause(st->timer);
    return card.card;
}
