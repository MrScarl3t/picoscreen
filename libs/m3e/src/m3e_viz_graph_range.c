#include "m3e_viz_graph_internal.h"
#include <math.h>

void m3e__graph_apply_range(graph_state_t *st, int32_t min, int32_t max) {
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
            m3e__graph_apply_range(st, 0, 100);
        return;
    }
    int32_t lo = mn < 10 ? 0 : mn - 10;
    if (lo > INT32_MAX - 10)
        lo = INT32_MAX - 10;
    int32_t hi = mx > INT32_MAX - 15 ? INT32_MAX : mx + 15;
    if (hi < lo + 10)
        hi = lo + 10;
    if (lo != st->ymin || hi != st->ymax)
        m3e__graph_apply_range(st, lo, hi);
}

void m3e__graph_recompute_range(graph_state_t *st) {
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

void m3e__graph_push_value(graph_state_t *st, lv_chart_series_t *ser, bool *primed, bool visible,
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
        m3e__graph_recompute_range(st);
    } else if (value != LV_CHART_POINT_NONE) {
        if (value < st->sample_min)
            st->sample_min = value;
        if (value > st->sample_max)
            st->sample_max = value;
        update_sample_range(st);
    }
}
