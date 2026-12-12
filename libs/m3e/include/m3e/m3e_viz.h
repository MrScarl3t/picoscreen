/*
 * Purpose: printer data visualisations: 30-point temperature graph, isometric bed mesh, spool ring.
 * Ownership: widgets belong to the caller's LVGL tree; mesh data freed on delete.
 * Thread/reentrancy: single UI thread only; updates invalidate the affected widget.
 * Allocation/lifetime: graph/mesh state allocated at create and freed on delete.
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

lv_obj_t *m3e_temp_graph_create(lv_obj_t *parent, int32_t min, int32_t max);
void m3e_temp_graph_push(lv_obj_t *graph, int32_t value);

/* Multi-series lines without point markers (up to 4 series per chart). */
m3e_graph_series_t *m3e_graph_add_series(lv_obj_t *graph, m3e_role_t role);
void m3e_graph_push_series(m3e_graph_series_t *series, int32_t value);

lv_obj_t *m3e_mesh_create(lv_obj_t *parent, int32_t cols, int32_t rows);
void m3e_mesh_set_point(lv_obj_t *mesh, int32_t col, int32_t row, float z);
void m3e_mesh_clear(lv_obj_t *mesh);

lv_obj_t *m3e_spool_ring_create(lv_obj_t *parent, int32_t size);
void m3e_spool_ring_set_value(lv_obj_t *spool, int32_t percent);

#ifdef __cplusplus
}
#endif

#endif /* M3E_VIZ_H */
