/*
 * Purpose: printer data visualisations: bounded multi-series temperature chart, rotary dial,
 *          isometric bed mesh, spool ring.
 * Ownership: widgets belong to the caller's LVGL tree; mesh data freed on delete.
 * Thread/reentrancy: single UI thread only; updates invalidate the affected widget.
 * Allocation/lifetime: graph/mesh/dial state allocated at create and freed on delete.
 * Related: m3e_tokens, m3e_color.
 */
#ifndef M3E_VIZ_H
#define M3E_VIZ_H

#include "m3e/m3e_tokens.h"

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct m3e_graph_series m3e_graph_series_t;

/* Reference printer series identities; colours are the fixed chart palette. */
typedef enum {
    M3E_SERIES_T0 = 0,
    M3E_SERIES_T1,
    M3E_SERIES_BED,
    M3E_SERIES_CHAMBER,
    M3E_SERIES_MCU,
    M3E_SERIES_HOST,
    M3E_SERIES_COUNT
} m3e_series_t;

/* Returns the series colour as 0xRRGGBB; unknown ids fall back to the outline grey. */
uint32_t m3e_series_rgb(m3e_series_t series);
lv_obj_t *m3e_series_legend_create(lv_obj_t *parent, m3e_series_t series, const char *label);
lv_obj_t *m3e_series_legend_label(lv_obj_t *pill);

lv_obj_t *m3e_temp_graph_create(lv_obj_t *parent, int32_t min, int32_t max);
void m3e_temp_graph_push(lv_obj_t *graph, int32_t value);

/* Fixed range by default (reference 20..230); auto-scale is opt-in per graph. */
void m3e_temp_graph_set_auto(lv_obj_t *graph, bool auto_scale);
void m3e_temp_graph_set_range(lv_obj_t *graph, int32_t min, int32_t max);

/* Multi-series lines without point markers (up to 6 add-on series per chart). */
m3e_graph_series_t *m3e_graph_add_series(lv_obj_t *graph, m3e_role_t role);
m3e_graph_series_t *m3e_graph_add_series_rgb(lv_obj_t *graph, uint32_t rgb);
void m3e_graph_push_series(m3e_graph_series_t *series, int32_t value);

/* Per-series visibility: hidden series keep accumulating samples for continuity. */
void m3e_graph_set_series_visible(m3e_graph_series_t *series, bool visible);
bool m3e_graph_series_visible(const m3e_graph_series_t *series);
void m3e_graph_set_visible_cb(m3e_graph_series_t *series, void (*cb)(void *user, bool visible),
                              void *user);
/* Series currently drawn: the lazy default line (if pushed) plus visible add-ons. */
size_t m3e_graph_visible_count(lv_obj_t *graph);

/* Rotary temperature dial: 270-degree arc, integer steps, centre readout. */
typedef void (*m3e_dial_changed_cb_t)(void *user, int32_t value);

lv_obj_t *m3e_temp_dial_create(lv_obj_t *parent, int32_t min, int32_t max);
/* Forces a 96/120 px square; the caller's container should reserve the same size. */
void m3e_temp_dial_set_size(lv_obj_t *dial, int32_t size);
void m3e_temp_dial_set_value(lv_obj_t *dial, int32_t value);
int32_t m3e_temp_dial_get_value(lv_obj_t *dial);
void m3e_temp_dial_set_range(lv_obj_t *dial, int32_t min, int32_t max);
/* Adds delta (1-degree granularity), clamps, and returns the new value. */
int32_t m3e_temp_dial_step(lv_obj_t *dial, int32_t delta);
/* Fires only for user drag/click/key changes, never for programmatic set_value. */
void m3e_temp_dial_set_changed_cb(lv_obj_t *dial, m3e_dial_changed_cb_t cb, void *user);

lv_obj_t *m3e_mesh_create(lv_obj_t *parent, int32_t cols, int32_t rows);
void m3e_mesh_set_point(lv_obj_t *mesh, int32_t col, int32_t row, float z);
void m3e_mesh_clear(lv_obj_t *mesh);

lv_obj_t *m3e_spool_ring_create(lv_obj_t *parent, int32_t size);
void m3e_spool_ring_set_value(lv_obj_t *spool, int32_t percent);
/* Sets the filament colour from 0xRRGGBB; 0 uses the theme primary role. */
void m3e_spool_ring_set_color(lv_obj_t *spool, uint32_t rgb);

void m3e_spool_ring_set_active(lv_obj_t *spool, bool active);
void m3e_spool_ring_set_paused(lv_obj_t *spool, bool paused);

#ifdef __cplusplus
}
#endif

#endif /* M3E_VIZ_H */
