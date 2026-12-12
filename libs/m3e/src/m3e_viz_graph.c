/*
 * Purpose: 30-point live temperature chart with token colours.
 * Ownership: chart and series state belong to the returned LVGL object.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: series state allocated at create and freed on delete.
 * Related: m3e_tokens.
 */
#include "m3e/m3e_viz.h"

#include "m3e/m3e_tokens.h"

#define M3E_GRAPH_POINTS 30

typedef struct {
    lv_chart_series_t *series;
    int32_t min, max;
} graph_state_t;

static void graph_delete(lv_event_t *e) {
    graph_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

lv_obj_t *m3e_temp_graph_create(lv_obj_t *parent, int32_t min, int32_t max) {
    lv_obj_t *chart = lv_chart_create(parent);
    lv_obj_set_scrollable(chart, false);
    lv_obj_set_size(chart, LV_PCT(100), 140);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, M3E_GRAPH_POINTS);
    lv_chart_set_update_mode(chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_axis_range(chart, LV_CHART_AXIS_PRIMARY_Y, min, max);
    lv_chart_set_div_line_count(chart, 4, 3);
    lv_obj_add_style(chart, m3e_bg_style(M3E_ROLE_SURFACE_CONTAINER), LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, m3e_color(M3E_ROLE_OUTLINE_VARIANT), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
    lv_obj_set_style_pad_all(chart, m3e_space(2), 0);

    graph_state_t *st = lv_malloc(sizeof(*st));
    if (!st)
        return chart;
    st->series = lv_chart_add_series(chart, m3e_color(M3E_ROLE_PRIMARY), LV_CHART_AXIS_PRIMARY_Y);
    if (!st->series) {
        lv_free(st);
        return chart;
    }
    st->min = min;
    st->max = max;
    lv_obj_set_user_data(chart, st);
    lv_obj_add_event_cb(chart, graph_delete, LV_EVENT_DELETE, st);
    for (int i = 0; i < M3E_GRAPH_POINTS; i++) {
        lv_chart_set_next_value(chart, st->series, min);
    }
    return chart;
}

void m3e_temp_graph_push(lv_obj_t *graph, int32_t value) {
    graph_state_t *st = graph ? lv_obj_get_user_data(graph) : NULL;
    if (!st || !st->series)
        return;
    if (value < st->min)
        value = st->min;
    if (value > st->max)
        value = st->max;
    lv_chart_set_next_value(graph, st->series, value);
}
