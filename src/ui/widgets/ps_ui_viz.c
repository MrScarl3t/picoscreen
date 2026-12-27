/*
 * Purpose: first-party temperature chart, series legend pill, and rotary dial visualisations.
 * Ownership: widgets belong to the caller's LVGL tree; chart series and dial state belong to
 *            the returned LVGL object.
 * Thread/reentrancy: single UI thread only; no shared state between widgets.
 * Allocation/lifetime: graph and dial state allocated at create and freed on LV_EVENT_DELETE;
 *                       legend pills use only LVGL objects.
 * Related: ui/widgets/ps_ui_viz.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_ui_viz.h"

#include <math.h>
#include <stdio.h>

#include "ui/ps_ui_m3.h"

#define PS_UI_M3_GRAPH_POINTS 128
#define PS_UI_M3_GRAPH_MAX_SERIES 6
#define PS_UI_M3_GRAPH_GRIDLINES 4
#define PS_UI_M3_GRAPH_INTERVALS (PS_UI_M3_GRAPH_GRIDLINES - 1)
#define PS_UI_M3_GRAPH_EMPTY_MAX (50 * PS_UI_M3_GRAPH_INTERVALS)
#define PS_UI_M3_DIAL_COMPACT 96
#define PS_UI_M3_DIAL_LARGE 120
#define PS_UI_M3_DIAL_STROKE 8

/* ---- Series palette and legend ---- */

static const uint32_t s_series_rgb[PS_UI_M3_SERIES_COUNT] = {
    [PS_UI_M3_SERIES_T0] = (239u << 16) | (68u << 8) | 68u,
    [PS_UI_M3_SERIES_T1] = (245u << 16) | (158u << 8) | 11u,
    [PS_UI_M3_SERIES_BED] = (56u << 16) | (189u << 8) | 248u,
    [PS_UI_M3_SERIES_CHAMBER] = (167u << 16) | (139u << 8) | 250u,
    [PS_UI_M3_SERIES_MCU] = (52u << 16) | (211u << 8) | 153u,
    [PS_UI_M3_SERIES_HOST] = (148u << 16) | (163u << 8) | 184u,
};

uint32_t ps_ui_m3_series_rgb(ps_ui_m3_series_t series) {
    if ((unsigned)series >= (unsigned)PS_UI_M3_SERIES_COUNT)
        return s_series_rgb[PS_UI_M3_SERIES_HOST];
    return s_series_rgb[series];
}

static lv_style_t s_legend_pill_style;
static lv_style_t s_legend_dot_style;
static bool s_legend_styles_ready;
static int32_t s_legend_scale = -1;

static void legend_styles_ensure(void) {
    if (!s_legend_styles_ready) {
        lv_style_init(&s_legend_pill_style);
        lv_style_set_min_height(&s_legend_pill_style, 0);
        lv_style_set_min_width(&s_legend_pill_style, 0);
        lv_style_set_shadow_width(&s_legend_pill_style, 0);
        lv_style_set_radius(&s_legend_pill_style, LV_RADIUS_CIRCLE);
        lv_style_set_bg_opa(&s_legend_pill_style, LV_OPA_COVER);
        lv_style_set_border_width(&s_legend_pill_style, 1);
        lv_style_set_border_opa(&s_legend_pill_style, LV_OPA_COVER);
        lv_style_set_pad_top(&s_legend_pill_style, 0);
        lv_style_set_pad_bottom(&s_legend_pill_style, 0);

        lv_style_init(&s_legend_dot_style);
        lv_style_set_radius(&s_legend_dot_style, LV_RADIUS_CIRCLE);
        lv_style_set_bg_opa(&s_legend_dot_style, LV_OPA_COVER);
        s_legend_styles_ready = true;
    }
    int32_t scale = ps_ui_m3_tokens_scale_pct();
    if (scale != s_legend_scale) {
        s_legend_scale = scale;
        lv_style_set_pad_left(&s_legend_pill_style, ps_ui_m3_scale_px(6));
        lv_style_set_pad_right(&s_legend_pill_style, ps_ui_m3_scale_px(6));
        lv_style_set_pad_column(&s_legend_pill_style, ps_ui_m3_scale_px(3));
    }
}

lv_obj_t *ps_ui_m3_series_legend_create(lv_obj_t *parent, ps_ui_m3_series_t series,
                                        const char *label) {
    legend_styles_ensure();
    lv_color_t color = ps_ui_m3_color_from_rgb(ps_ui_m3_series_rgb(series));
    lv_color_t surface = ps_ui_m3_role_color(PS_UI_M3_ROLE_SURFACE_LOW);
    lv_obj_t *pill = lv_button_create(parent);
    lv_obj_set_scrollable(pill, false);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, ps_ui_m3_scale_px(20));
    lv_obj_set_ext_click_area(pill, ps_ui_m3_scale_px(14));
    lv_obj_add_style(pill, &s_legend_pill_style, 0);
    ps_ui_m3_color(pill, LV_STYLE_BG_COLOR, lv_color_mix(color, surface, LV_OPA_10), 0);
    ps_ui_m3_color(pill, LV_STYLE_BORDER_COLOR, lv_color_mix(color, surface, LV_OPA_40), 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *dot = lv_obj_create(pill);
    lv_obj_remove_style_all(dot);
    lv_obj_set_clickable(dot, false);
    lv_obj_set_scrollable(dot, false);
    lv_obj_set_size(dot, ps_ui_m3_scale_px(6), ps_ui_m3_scale_px(6));
    lv_obj_add_style(dot, &s_legend_dot_style, 0);
    ps_ui_m3_color(dot, LV_STYLE_BG_COLOR, color, 0);

    lv_obj_t *text =
        ps_ui_m3_label_create(pill, label, PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_clickable(text, false);
    return pill;
}

lv_obj_t *ps_ui_m3_series_legend_label(lv_obj_t *pill) {
    return pill ? lv_obj_get_child(pill, 1) : NULL;
}

/* ---- Multi-series temperature chart ---- */

struct ps_ui_m3_graph_series {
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
    ps_ui_m3_graph_series_t extra[PS_UI_M3_GRAPH_MAX_SERIES];
    uint8_t extra_count;
    lv_obj_t *grid[PS_UI_M3_GRAPH_GRIDLINES];
    int32_t fallback_min, fallback_max;
    int32_t ymin, ymax;
    int32_t sample_min, sample_max;
    bool auto_scale;
} ps_ui_m3_graph_state_t;

static void ps_ui_m3__graph_apply_range(ps_ui_m3_graph_state_t *st, int32_t min, int32_t max);
static void ps_ui_m3__graph_recompute_range(ps_ui_m3_graph_state_t *st);
static void ps_ui_m3__graph_push_value(ps_ui_m3_graph_state_t *st, lv_chart_series_t *ser,
                                       bool *primed, bool visible, int32_t value);

static ps_ui_m3_graph_state_t *graph_state(lv_obj_t *chart) {
    return chart ? lv_obj_get_user_data(chart) : NULL;
}

static void ps_ui_m3__graph_apply_range(ps_ui_m3_graph_state_t *st, int32_t min, int32_t max) {
    if (!st)
        return;
    if (max <= min)
        max = min + 1;
    st->ymin = min;
    st->ymax = max;
    lv_chart_set_axis_range(st->chart, LV_CHART_AXIS_PRIMARY_Y, min, max);
    double span = (double)max - min;
    for (int i = 0; i < PS_UI_M3_GRAPH_GRIDLINES; i++) {
        if (!st->grid[i])
            continue;
        int32_t v = (int32_t)lround((double)max - span * i / PS_UI_M3_GRAPH_INTERVALS);
        lv_label_set_text_fmt(st->grid[i], "%d", (int)v);
    }
}

static void scan_series(const ps_ui_m3_graph_state_t *st, lv_chart_series_t *ser, int32_t *mn,
                        int32_t *mx) {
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

static void update_sample_range(ps_ui_m3_graph_state_t *st) {
    int32_t mn = st->sample_min, mx = st->sample_max;
    if (mn > mx) {
        if (st->ymin != 0 || st->ymax != PS_UI_M3_GRAPH_EMPTY_MAX)
            ps_ui_m3__graph_apply_range(st, 0, PS_UI_M3_GRAPH_EMPTY_MAX);
        return;
    }
    int32_t lo = mn >= 0 && mn < 10 ? 0 : mn < INT32_MIN + 10 ? INT32_MIN : mn - 10;
    int32_t hi = mx > INT32_MAX - 15 ? INT32_MAX : mx + 15;
    const int64_t tick_steps[] = {5, 10, 20, 50};
    int64_t span = (int64_t)hi - lo;
    int64_t step = 0;
    for (unsigned i = 0;; i++) {
        if (i < sizeof(tick_steps) / sizeof(tick_steps[0])) {
            step = tick_steps[i];
        } else if (step == 50) {
            int64_t span_unit = 50 * PS_UI_M3_GRAPH_INTERVALS;
            step = ((span + span_unit - 1) / span_unit) * 50;
            if (step < 100)
                step = 100;
        } else {
            step += 50;
        }
        int64_t remainder = lo % step;
        int64_t snapped_lo = lo - remainder;
        if (remainder < 0)
            snapped_lo -= step;
        int64_t snapped_hi = snapped_lo + PS_UI_M3_GRAPH_INTERVALS * step;
        /* Aligning the lower bound can consume part of the candidate span. */
        if (snapped_hi < hi)
            continue;
        if (snapped_lo >= INT32_MIN && snapped_hi <= INT32_MAX) {
            lo = (int32_t)snapped_lo;
            hi = (int32_t)snapped_hi;
        }
        break;
    }
    if (lo != st->ymin || hi != st->ymax)
        ps_ui_m3__graph_apply_range(st, lo, hi);
}

static void ps_ui_m3__graph_recompute_range(ps_ui_m3_graph_state_t *st) {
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

static void ps_ui_m3__graph_push_value(ps_ui_m3_graph_state_t *st, lv_chart_series_t *ser,
                                       bool *primed, bool visible, int32_t value) {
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
        ps_ui_m3__graph_recompute_range(st);
    } else if (value != LV_CHART_POINT_NONE) {
        if (value < st->sample_min)
            st->sample_min = value;
        if (value > st->sample_max)
            st->sample_max = value;
        update_sample_range(st);
    }
}

static void position_grid(const ps_ui_m3_graph_state_t *st) {
    if (!st)
        return;
    int32_t ch = lv_obj_get_content_height(st->chart);
    int32_t x = ps_ui_m3_scale_px(2) - lv_obj_get_style_pad_left(st->chart, LV_PART_MAIN);
    for (int i = 0; i < PS_UI_M3_GRAPH_GRIDLINES; i++) {
        if (!st->grid[i])
            continue;
        int32_t y = (int32_t)((int64_t)ch * i / (PS_UI_M3_GRAPH_GRIDLINES - 1)) - 6;
        /* Degree labels sit inside the left gutter reserved by pad_left. */
        lv_obj_align(st->grid[i], LV_ALIGN_TOP_LEFT, x, y);
    }
}

static void graph_size_event(lv_event_t *e) {
    position_grid(graph_state(lv_event_get_current_target(e)));
}

static void graph_delete(lv_event_t *e) {
    ps_ui_m3_graph_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

static void add_grid_labels(ps_ui_m3_graph_state_t *st) {
    for (int i = 0; i < PS_UI_M3_GRAPH_GRIDLINES; i++) {
        st->grid[i] = ps_ui_m3_label_create(st->chart, "", PS_UI_M3_TEXT_MICRO,
                                            PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_ignore_layout(st->grid[i], true);
    }
}

lv_obj_t *ps_ui_m3_temp_graph_create(lv_obj_t *parent, int32_t min, int32_t max) {
    lv_obj_t *chart = lv_chart_create(parent);
    lv_obj_set_scrollable(chart, false);
    lv_obj_set_size(chart, LV_PCT(100), ps_ui_m3_scale_px(140));
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart, PS_UI_M3_GRAPH_POINTS);
    lv_chart_set_update_mode(chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_div_line_count(chart, PS_UI_M3_GRAPH_GRIDLINES, 4);
    ps_ui_m3_num(chart, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(chart, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(chart, LV_STYLE_PAD_LEFT, ps_ui_m3_scale_px(30), 0);
    ps_ui_m3_num(chart, LV_STYLE_PAD_RIGHT, ps_ui_m3_scale_px(6), 0);
    ps_ui_m3_num(chart, LV_STYLE_PAD_TOP, ps_ui_m3_scale_px(10), 0);
    ps_ui_m3_num(chart, LV_STYLE_PAD_BOTTOM, ps_ui_m3_scale_px(6), 0);
    /* Dashed hairline gridlines; series lines use LV_PART_ITEMS and stay solid. */
    ps_ui_m3_num(chart, LV_STYLE_LINE_WIDTH, 1, LV_PART_MAIN);
    ps_ui_m3_num(chart, LV_STYLE_LINE_DASH_WIDTH, 3, LV_PART_MAIN);
    ps_ui_m3_num(chart, LV_STYLE_LINE_DASH_GAP, 3, LV_PART_MAIN);
    ps_ui_m3_role(chart, LV_STYLE_LINE_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, LV_PART_MAIN);
    ps_ui_m3_num(chart, LV_STYLE_LINE_OPA, LV_OPA_COVER, LV_PART_MAIN);
    ps_ui_m3_num(chart, LV_STYLE_WIDTH, 0, LV_PART_ITEMS);
    ps_ui_m3_num(chart, LV_STYLE_HEIGHT, 0, LV_PART_ITEMS);
    ps_ui_m3_num(chart, LV_STYLE_BG_OPA, LV_OPA_TRANSP, LV_PART_ITEMS);
    ps_ui_m3_num(chart, LV_STYLE_LINE_WIDTH, 2, LV_PART_ITEMS);
    ps_ui_m3_num(chart, LV_STYLE_LINE_OPA, LV_OPA_COVER, LV_PART_ITEMS);
    ps_ui_m3_num(chart, LV_STYLE_WIDTH, 0, LV_PART_INDICATOR);
    ps_ui_m3_num(chart, LV_STYLE_HEIGHT, 0, LV_PART_INDICATOR);

    ps_ui_m3_graph_state_t *st = lv_malloc(sizeof(*st));
    if (!st)
        return chart;
    lv_memset(st, 0, sizeof(*st));
    st->chart = chart;
    st->fallback_min = min;
    st->fallback_max = max;
    lv_obj_set_user_data(chart, st);
    if (!lv_obj_add_event_cb(chart, graph_delete, LV_EVENT_DELETE, st)) {
        lv_obj_set_user_data(chart, NULL);
        lv_free(st);
        return chart;
    }
    if (!lv_obj_add_event_cb(chart, graph_size_event, LV_EVENT_SIZE_CHANGED, NULL)) {
        lv_obj_remove_event_cb(chart, graph_delete);
        lv_obj_set_user_data(chart, NULL);
        lv_free(st);
        return chart;
    }
    add_grid_labels(st);
    ps_ui_m3__graph_apply_range(st, min, max);
    return chart;
}

static ps_ui_m3_graph_series_t *add_series_color(lv_obj_t *graph, lv_color_t color) {
    ps_ui_m3_graph_state_t *st = graph_state(graph);
    if (!st || st->extra_count >= PS_UI_M3_GRAPH_MAX_SERIES)
        return NULL;
    lv_chart_series_t *series = lv_chart_add_series(graph, color, LV_CHART_AXIS_PRIMARY_Y);
    if (!series)
        return NULL;
    ps_ui_m3_graph_series_t *slot = &st->extra[st->extra_count++];
    slot->chart = graph;
    slot->series = series;
    slot->primed = false;
    slot->visible = true;
    slot->cb = NULL;
    slot->user = NULL;
    return slot;
}

ps_ui_m3_graph_series_t *ps_ui_m3_graph_add_series(lv_obj_t *graph, ps_ui_m3_color_role_t role) {
    return add_series_color(graph, ps_ui_m3_role_color(role));
}

ps_ui_m3_graph_series_t *ps_ui_m3_graph_add_series_rgb(lv_obj_t *graph, uint32_t rgb) {
    return add_series_color(graph, ps_ui_m3_color_from_rgb(rgb));
}

void ps_ui_m3_graph_push_series(ps_ui_m3_graph_series_t *series, int32_t value) {
    if (!series || !series->chart || !series->series)
        return;
    ps_ui_m3_graph_state_t *st = graph_state(series->chart);
    if (st)
        ps_ui_m3__graph_push_value(st, series->series, &series->primed, series->visible, value);
}

void ps_ui_m3_temp_graph_push(lv_obj_t *graph, int32_t value) {
    ps_ui_m3_graph_state_t *st = graph_state(graph);
    if (!st)
        return;
    if (!st->series) {
        st->series = lv_chart_add_series(graph, ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY),
                                         LV_CHART_AXIS_PRIMARY_Y);
        if (!st->series)
            return;
    }
    ps_ui_m3__graph_push_value(st, st->series, &st->primed, true, value);
}

void ps_ui_m3_graph_set_series_visible(ps_ui_m3_graph_series_t *series, bool visible) {
    if (!series || !series->chart || !series->series)
        return;
    if (series->visible == visible)
        return;
    series->visible = visible;
    lv_chart_hide_series(series->chart, series->series, !visible);
    ps_ui_m3__graph_recompute_range(graph_state(series->chart));
    if (series->cb)
        series->cb(series->user, visible);
}

bool ps_ui_m3_graph_series_visible(const ps_ui_m3_graph_series_t *series) {
    return series ? series->visible : false;
}

void ps_ui_m3_graph_set_visible_cb(ps_ui_m3_graph_series_t *series,
                                   void (*cb)(void *user, bool visible), void *user) {
    if (!series)
        return;
    series->cb = cb;
    series->user = user;
}

size_t ps_ui_m3_graph_visible_count(lv_obj_t *graph) {
    ps_ui_m3_graph_state_t *st = graph_state(graph);
    if (!st)
        return 0;
    size_t count = st->series ? 1 : 0;
    for (uint8_t i = 0; i < st->extra_count; i++) {
        if (st->extra[i].visible)
            count++;
    }
    return count;
}

void ps_ui_m3_temp_graph_set_auto(lv_obj_t *graph, bool auto_scale) {
    ps_ui_m3_graph_state_t *st = graph_state(graph);
    if (!st)
        return;
    st->auto_scale = auto_scale;
    if (auto_scale)
        ps_ui_m3__graph_recompute_range(st);
    else
        ps_ui_m3__graph_apply_range(st, st->fallback_min, st->fallback_max);
}

void ps_ui_m3_temp_graph_set_range(lv_obj_t *graph, int32_t min, int32_t max) {
    ps_ui_m3_graph_state_t *st = graph_state(graph);
    if (!st)
        return;
    if (max <= min)
        max = min + 1;
    st->fallback_min = min;
    st->fallback_max = max;
    if (!st->auto_scale)
        ps_ui_m3__graph_apply_range(st, min, max);
}

/* ---- Rotary temperature dial ---- */

typedef struct {
    lv_obj_t *arc;
    lv_obj_t *value;
    int32_t min, max;
    ps_ui_m3_dial_changed_cb_t cb;
    void *user;
    bool syncing;
} ps_ui_m3_dial_state_t;

static ps_ui_m3_dial_state_t *dial_state(lv_obj_t *dial) {
    return dial ? lv_obj_get_user_data(dial) : NULL;
}

static void paint_value(ps_ui_m3_dial_state_t *st) {
    if (!st || !st->value)
        return;
    char text[8];
    snprintf(text, sizeof(text), "%d", (int)lv_arc_get_value(st->arc));
    lv_label_set_text(st->value, text);
}

static void dial_changed(lv_event_t *e) {
    ps_ui_m3_dial_state_t *st = lv_event_get_user_data(e);
    if (!st)
        return;
    paint_value(st);
    if (!st->syncing && st->cb)
        st->cb(st->user, lv_arc_get_value(st->arc));
}

static void dial_delete(lv_event_t *e) {
    ps_ui_m3_dial_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

lv_obj_t *ps_ui_m3_temp_dial_create(lv_obj_t *parent, int32_t min, int32_t max) {
    int32_t size =
        ps_ui_m3_scale_px(ps_ui_m3_tokens_compact() ? PS_UI_M3_DIAL_COMPACT : PS_UI_M3_DIAL_LARGE);
    if (max <= min)
        max = min + 1;

    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_scrollable(arc, false);
    lv_obj_set_size(arc, size, size);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    ps_ui_m3_num(arc, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(arc, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(arc, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(arc, LV_STYLE_PAD_RIGHT, 0, 0);
    ps_ui_m3_num(arc, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(arc, LV_STYLE_PAD_BOTTOM, 0, 0);
    ps_ui_m3_num(arc, LV_STYLE_ARC_WIDTH, ps_ui_m3_scale_px(PS_UI_M3_DIAL_STROKE), LV_PART_MAIN);
    ps_ui_m3_num(arc, LV_STYLE_ARC_WIDTH, ps_ui_m3_scale_px(PS_UI_M3_DIAL_STROKE),
                 LV_PART_INDICATOR);
    ps_ui_m3_num(arc, LV_STYLE_ARC_ROUNDED, true, LV_PART_MAIN);
    ps_ui_m3_num(arc, LV_STYLE_ARC_ROUNDED, true, LV_PART_INDICATOR);
    ps_ui_m3_role(arc, LV_STYLE_ARC_COLOR, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH, LV_PART_MAIN);
    ps_ui_m3_role(arc, LV_STYLE_ARC_COLOR, PS_UI_M3_ROLE_PRIMARY, LV_PART_INDICATOR);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, 0, 270);
    lv_arc_set_mode(arc, LV_ARC_MODE_NORMAL);
    lv_arc_set_range(arc, min, max);
    lv_arc_set_value(arc, min);

    ps_ui_m3_dial_state_t *st = lv_malloc(sizeof(*st));
    if (st) {
        lv_memset(st, 0, sizeof(*st));
        st->arc = arc;
        st->min = min;
        st->max = max;
        lv_obj_set_user_data(arc, st);
        if (!lv_obj_add_event_cb(arc, dial_delete, LV_EVENT_DELETE, st)) {
            lv_obj_set_user_data(arc, NULL);
            lv_free(st);
            st = NULL;
        } else if (!lv_obj_add_event_cb(arc, dial_changed, LV_EVENT_VALUE_CHANGED, st)) {
            lv_obj_remove_event_cb(arc, dial_delete);
            lv_obj_set_user_data(arc, NULL);
            lv_free(st);
            st = NULL;
        }
    }

    lv_obj_t *value =
        ps_ui_m3_label_create(arc, "0", PS_UI_M3_TEXT_HEADLINE, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_m3_ptr(value, LV_STYLE_TEXT_FONT, ps_ui_m3_font_resolve(ps_ui_m3_font_base(28)), 0);
    lv_obj_align(value, LV_ALIGN_CENTER, 0, -ps_ui_m3_scale_px(6));
    lv_obj_t *unit =
        ps_ui_m3_label_create(arc, "°C", PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_align(unit, LV_ALIGN_CENTER, 0, ps_ui_m3_scale_px(18));
    if (st)
        st->value = value;
    paint_value(st);
    return arc;
}

void ps_ui_m3_temp_dial_set_size(lv_obj_t *dial, int32_t size) {
    ps_ui_m3_dial_state_t *st = dial_state(dial);
    if (!st || size < 56)
        return;
    lv_obj_set_size(st->arc, size, size);
}

void ps_ui_m3_temp_dial_set_value(lv_obj_t *dial, int32_t value) {
    ps_ui_m3_dial_state_t *st = dial_state(dial);
    if (!st)
        return;
    st->syncing = true;
    lv_arc_set_value(st->arc, value);
    paint_value(st);
    st->syncing = false;
}

int32_t ps_ui_m3_temp_dial_get_value(lv_obj_t *dial) {
    ps_ui_m3_dial_state_t *st = dial_state(dial);
    return st ? lv_arc_get_value(st->arc) : 0;
}

void ps_ui_m3_temp_dial_set_range(lv_obj_t *dial, int32_t min, int32_t max) {
    ps_ui_m3_dial_state_t *st = dial_state(dial);
    if (!st)
        return;
    if (max <= min)
        max = min + 1;
    st->min = min;
    st->max = max;
    st->syncing = true;
    lv_arc_set_range(st->arc, min, max);
    lv_arc_set_value(st->arc, lv_arc_get_value(st->arc));
    paint_value(st);
    st->syncing = false;
}

int32_t ps_ui_m3_temp_dial_step(lv_obj_t *dial, int32_t delta) {
    ps_ui_m3_dial_state_t *st = dial_state(dial);
    if (!st)
        return 0;
    int32_t value = lv_arc_get_value(st->arc) + delta;
    if (value < st->min)
        value = st->min;
    if (value > st->max)
        value = st->max;
    ps_ui_m3_temp_dial_set_value(dial, value);
    return value;
}

void ps_ui_m3_temp_dial_set_changed_cb(lv_obj_t *dial, ps_ui_m3_dial_changed_cb_t cb, void *user) {
    ps_ui_m3_dial_state_t *st = dial_state(dial);
    if (!st)
        return;
    st->cb = cb;
    st->user = user;
}
