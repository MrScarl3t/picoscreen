/*
 * Purpose: bounded live temperature chart with dashed gridlines, left-side degree labels
 *          and exact per-series RGB colours.
 * Ownership: chart, gridline labels and series state belong to the returned LVGL object.
 * Thread/reentrancy: single UI thread only; no shared state between charts.
 * Allocation/lifetime: one state block (<= 128 points * 6 series); default line lazy.
 * Related: m3e_tokens (MICRO text role), m3e_viz_spool, m3e_viz_mesh.
 */
#include "m3e/m3e_viz.h"

#include <math.h>

#include "m3e/m3e_tokens.h"

#define M3E_GRAPH_POINTS 128
#define M3E_GRAPH_MAX_SERIES 6
#define M3E_GRAPH_GRIDLINES 4

struct m3e_graph_series {
    lv_obj_t *chart;
    lv_chart_series_t *series;
    bool primed;
    bool visible;
    void (*cb)(void *user, bool visible);
    void *user;
};

typedef struct {
    lv_obj_t *chart;
    lv_chart_series_t *series;
    bool primed;
    m3e_graph_series_t extra[M3E_GRAPH_MAX_SERIES];
    uint8_t extra_count;
    lv_obj_t *grid[M3E_GRAPH_GRIDLINES];
    int32_t fallback_min, fallback_max;
    int32_t ymin, ymax;
    int32_t sample_min, sample_max;
    bool auto_scale;
} graph_state_t;

static graph_state_t *graph_state(lv_obj_t *chart) {
    return chart ? lv_obj_get_user_data(chart) : NULL;
}

static void position_grid(const graph_state_t *st) {
    if (!st)
        return;
    int32_t ch = lv_obj_get_content_height(st->chart);
    int32_t x = m3e_scale_px(2) - lv_obj_get_style_pad_left(st->chart, LV_PART_MAIN);
    for (int i = 0; i < M3E_GRAPH_GRIDLINES; i++) {
        if (!st->grid[i])
            continue;
        int32_t y = (int32_t)((int64_t)ch * i / (M3E_GRAPH_GRIDLINES - 1)) - 6;
        /* Degree labels sit inside the left gutter reserved by pad_left. */
        lv_obj_align(st->grid[i], LV_ALIGN_TOP_LEFT, x, y);
    }
}

static void apply_range(graph_state_t *st, int32_t min, int32_t max) {
    if (!st)
        return;
    if (max <= min)
        max = min + 1;
    st->ymin = min;
    st->ymax = max;
    lv_chart_set_axis_range(st->chart, LV_CHART_AXIS_PRIMARY_Y, min, max);
    double span = (double)max - min;
    for (int i = 0; i < M3E_GRAPH_GRIDLINES; i++) {
        if (!st->grid[i])
            continue;
        int32_t v = (int32_t)lround((double)max - span * i / (M3E_GRAPH_GRIDLINES - 1));
        lv_label_set_text_fmt(st->grid[i], "%d", (int)v);
    }
}

static void scan_series(const graph_state_t *st, lv_chart_series_t *ser, int32_t *mn, int32_t *mx) {
    int32_t *vals = lv_chart_get_series_y_array(st->chart, ser);
    if (!vals)
        return;
    uint32_t n = lv_chart_get_point_count(st->chart);
    for (uint32_t i = 0; i < n; i++) {
        int32_t v = vals[i];
        if (v == LV_CHART_POINT_NONE)
            continue;
        if (v < *mn)
            *mn = v;
        if (v > *mx)
            *mx = v;
    }
}

static void update_sample_range(graph_state_t *st) {
    int32_t mn = st->sample_min, mx = st->sample_max;
    if (mn > mx) {
        if (st->ymin != 0 || st->ymax != 100)
            apply_range(st, 0, 100);
        return;
    }
    int32_t lo = mn < 10 ? 0 : mn - 10;
    if (lo > INT32_MAX - 10)
        lo = INT32_MAX - 10;
    int32_t hi = mx > INT32_MAX - 15 ? INT32_MAX : mx + 15;
    if (hi < lo + 10)
        hi = lo + 10;
    if (lo != st->ymin || hi != st->ymax)
        apply_range(st, lo, hi);
}

static void recompute_range(graph_state_t *st) {
    if (!st || !st->auto_scale)
        return;
    int32_t mn = INT32_MAX, mx = INT32_MIN;
    /* Auto-scale tracks only series the user can actually see: toggling a pill
     * off must immediately re-fit the axis to the remaining curves. */
    if (st->primed)
        scan_series(st, st->series, &mn, &mx);
    for (uint8_t i = 0; i < st->extra_count; i++) {
        if (st->extra[i].primed && st->extra[i].visible)
            scan_series(st, st->extra[i].series, &mn, &mx);
    }
    st->sample_min = mn;
    st->sample_max = mx;
    update_sample_range(st);
}

static void push_value(graph_state_t *st, lv_chart_series_t *ser, bool *primed, bool visible,
                       int32_t value) {
    int32_t previous = LV_CHART_POINT_NONE;
    if (!*primed) {
        /* Prime the whole history so an idle curve spans the full chart width. */
        lv_chart_set_all_values(st->chart, ser, value);
        *primed = true;
    } else {
        if (st->auto_scale && visible) {
            const int32_t *points = lv_chart_get_series_y_array(st->chart, ser);
            previous = points[lv_chart_get_x_start_point(st->chart, ser)];
        }
        lv_chart_set_next_value(st->chart, ser, value);
    }
    if (!st->auto_scale || !visible || previous == value)
        return;

    /* Only losing a visible extreme requires inspecting historical points. */
    if (previous != LV_CHART_POINT_NONE &&
        ((previous == st->sample_min && (value == LV_CHART_POINT_NONE || value > previous)) ||
         (previous == st->sample_max && (value == LV_CHART_POINT_NONE || value < previous)))) {
        recompute_range(st);
    } else if (value != LV_CHART_POINT_NONE) {
        if (value < st->sample_min)
            st->sample_min = value;
        if (value > st->sample_max)
            st->sample_max = value;
        update_sample_range(st);
    }
}

static void graph_size_event(lv_event_t *e) {
    position_grid(graph_state(lv_event_get_current_target(e)));
}

static void graph_delete(lv_event_t *e) {
    graph_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

static void add_grid_labels(graph_state_t *st) {
    for (int i = 0; i < M3E_GRAPH_GRIDLINES; i++) {
        st->grid[i] = m3e_label_create(st->chart, "", M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_ignore_layout(st->grid[i], true);
    }
}

lv_obj_t *m3e_temp_graph_create(lv_obj_t *parent, int32_t min, int32_t max) {
    lv_obj_t *chart = lv_chart_create(parent);
    lv_obj_set_scrollable(chart, false);
    lv_obj_set_size(chart, LV_PCT(100), m3e_scale_px(140));
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, M3E_GRAPH_POINTS);
    lv_chart_set_update_mode(chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_div_line_count(chart, M3E_GRAPH_GRIDLINES, 4);
    lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chart, 0, 0);
    lv_obj_set_style_pad_left(chart, m3e_scale_px(30), 0);
    lv_obj_set_style_pad_right(chart, m3e_scale_px(6), 0);
    lv_obj_set_style_pad_top(chart, m3e_scale_px(10), 0);
    lv_obj_set_style_pad_bottom(chart, m3e_scale_px(6), 0);
    /* Dashed hairline gridlines; series lines use LV_PART_ITEMS and stay solid. */
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_dash_width(chart, 3, LV_PART_MAIN);
    lv_obj_set_style_line_dash_gap(chart, 3, LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, m3e_color(M3E_ROLE_OUTLINE_VARIANT), LV_PART_MAIN);
    lv_obj_set_style_line_opa(chart, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, LV_PART_ITEMS);
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_line_opa(chart, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR);

    graph_state_t *st = lv_malloc(sizeof(*st));
    if (!st)
        return chart;
    lv_memset(st, 0, sizeof(*st));
    st->chart = chart;
    st->fallback_min = min;
    st->fallback_max = max;
    lv_obj_set_user_data(chart, st);
    lv_obj_add_event_cb(chart, graph_delete, LV_EVENT_DELETE, st);
    lv_obj_add_event_cb(chart, graph_size_event, LV_EVENT_SIZE_CHANGED, NULL);
    add_grid_labels(st);
    apply_range(st, min, max);
    return chart;
}

static m3e_graph_series_t *add_series_color(lv_obj_t *graph, lv_color_t color) {
    graph_state_t *st = graph_state(graph);
    if (!st || st->extra_count >= M3E_GRAPH_MAX_SERIES)
        return NULL;
    lv_chart_series_t *series = lv_chart_add_series(graph, color, LV_CHART_AXIS_PRIMARY_Y);
    if (!series)
        return NULL;
    m3e_graph_series_t *slot = &st->extra[st->extra_count++];
    slot->chart = graph;
    slot->series = series;
    slot->primed = false;
    slot->visible = true;
    slot->cb = NULL;
    slot->user = NULL;
    return slot;
}

m3e_graph_series_t *m3e_graph_add_series(lv_obj_t *graph, m3e_role_t role) {
    return add_series_color(graph, m3e_color(role));
}

m3e_graph_series_t *m3e_graph_add_series_rgb(lv_obj_t *graph, uint32_t rgb) {
    return add_series_color(graph, lv_color_hex(rgb));
}

void m3e_graph_push_series(m3e_graph_series_t *series, int32_t value) {
    if (!series || !series->chart || !series->series)
        return;
    graph_state_t *st = graph_state(series->chart);
    if (st)
        push_value(st, series->series, &series->primed, series->visible, value);
}

void m3e_temp_graph_push(lv_obj_t *graph, int32_t value) {
    graph_state_t *st = graph_state(graph);
    if (!st)
        return;
    if (!st->series) {
        st->series =
            lv_chart_add_series(graph, m3e_color(M3E_ROLE_PRIMARY), LV_CHART_AXIS_PRIMARY_Y);
        if (!st->series)
            return;
    }
    push_value(st, st->series, &st->primed, true, value);
}

static const uint32_t s_series_rgb[M3E_SERIES_COUNT] = {
    [M3E_SERIES_T0] = 0xEF4444u,      [M3E_SERIES_T1] = 0xF59E0Bu,  [M3E_SERIES_BED] = 0x38BDF8u,
    [M3E_SERIES_CHAMBER] = 0xA78BFAu, [M3E_SERIES_MCU] = 0x34D399u, [M3E_SERIES_HOST] = 0x94A3B8u,
};

uint32_t m3e_series_rgb(m3e_series_t series) {
    if ((unsigned)series >= (unsigned)M3E_SERIES_COUNT)
        return s_series_rgb[M3E_SERIES_HOST];
    return s_series_rgb[series];
}

void m3e_graph_set_series_visible(m3e_graph_series_t *series, bool visible) {
    if (!series || !series->chart || !series->series)
        return;
    if (series->visible == visible)
        return;
    series->visible = visible;
    lv_chart_hide_series(series->chart, series->series, !visible);
    recompute_range(graph_state(series->chart));
    if (series->cb)
        series->cb(series->user, visible);
}

bool m3e_graph_series_visible(const m3e_graph_series_t *series) {
    return series ? series->visible : false;
}

void m3e_graph_set_visible_cb(m3e_graph_series_t *series, void (*cb)(void *user, bool visible),
                              void *user) {
    if (!series)
        return;
    series->cb = cb;
    series->user = user;
}

size_t m3e_graph_visible_count(lv_obj_t *graph) {
    graph_state_t *st = graph_state(graph);
    if (!st)
        return 0;
    size_t count = st->series ? 1 : 0;
    for (uint8_t i = 0; i < st->extra_count; i++) {
        if (st->extra[i].visible)
            count++;
    }
    return count;
}

void m3e_temp_graph_set_auto(lv_obj_t *graph, bool auto_scale) {
    graph_state_t *st = graph_state(graph);
    if (!st)
        return;
    st->auto_scale = auto_scale;
    if (auto_scale)
        recompute_range(st);
    else
        apply_range(st, st->fallback_min, st->fallback_max);
}

void m3e_temp_graph_set_range(lv_obj_t *graph, int32_t min, int32_t max) {
    graph_state_t *st = graph_state(graph);
    if (!st)
        return;
    if (max <= min)
        max = min + 1;
    st->fallback_min = min;
    st->fallback_max = max;
    if (!st->auto_scale)
        apply_range(st, min, max);
}
