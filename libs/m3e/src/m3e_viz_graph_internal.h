/* Purpose: Private graph state and auto-scale range helpers. */
/* Ownership: State belongs to the chart object. */
/* Threading: Single UI thread. */
/* Lifetime: Freed when chart is deleted. */
/* Related: m3e_viz_graph.c, m3e_viz_graph_range.c. */
#ifndef M3E_VIZ_GRAPH_INTERNAL_H
#define M3E_VIZ_GRAPH_INTERNAL_H
#include "m3e/m3e_viz.h"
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

void m3e__graph_apply_range(graph_state_t *st, int32_t min, int32_t max);
void m3e__graph_recompute_range(graph_state_t *st);
void m3e__graph_push_value(graph_state_t *st, lv_chart_series_t *ser, bool *primed, bool visible,
                           int32_t value);
#endif
