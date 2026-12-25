/*
 * Purpose: isometric up-to-9x9 bed-mesh visualisation with per-cell height colouring.
 * Ownership: mesh state is allocated by the widget and freed on LV_EVENT_DELETE.
 * Thread/reentrancy: single UI thread only; point updates invalidate the widget.
 * Allocation/lifetime: one fixed state block per mesh, no per-frame allocation.
 * Related: ui/ps_ui_m3.h, ui/widgets/ps_viz_mesh.c.
 */
#ifndef PS_VIZ_MESH_H
#define PS_VIZ_MESH_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Creates a mesh visualisation parented to parent; cols/rows clamp to 2..9. */
lv_obj_t *ps_viz_mesh_create(lv_obj_t *parent, int32_t cols, int32_t rows);
/* Writes one finite z value and recomputes extents over written cells only. */
void ps_viz_mesh_set_point(lv_obj_t *mesh, int32_t col, int32_t row, float z);
/* Clears all z values, written-cell mask, and extents. */
void ps_viz_mesh_clear(lv_obj_t *mesh);
/* Reports extents over written cells; returns has_data (false when empty). */
bool ps_viz_mesh_get_range(const lv_obj_t *mesh, float *zmin, float *zmax);

#ifdef __cplusplus
}
#endif

#endif /* PS_VIZ_MESH_H */
