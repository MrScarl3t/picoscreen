/*
 * Purpose: three-sector SDF filament spool visualisation with a percent readout.
 * Ownership: parent tree owns the spool; spool owns its raster, state, and rotation timer.
 * Thread/reentrancy: single UI thread only; setters invalidate the spool in place.
 * Allocation/lifetime: one bounded ARGB8888 buffer and state block per spool, freed on delete.
 * Related: ui/ps_ui_m3.h, ui/widgets/ps_viz_spool.c
 */
#ifndef PS_VIZ_SPOOL_H
#define PS_VIZ_SPOOL_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Creates a spool centred in parent; size clamps to 24..128 px. */
lv_obj_t *ps_viz_spool_create(lv_obj_t *parent, int32_t size);
/* Sets the displayed fill percent, clamped to 0..100. */
void ps_viz_spool_set_value(lv_obj_t *spool, int32_t percent);
/* Sets the filament colour as 0xRRGGBB; 0 follows the theme primary role. */
void ps_viz_spool_set_color(lv_obj_t *spool, uint32_t rgb);
/* Enables the decorative active halo and rotation when visible. */
void ps_viz_spool_set_active(lv_obj_t *spool, bool active);
/* Pauses or resumes decorative rotation without changing the active halo. */
void ps_viz_spool_set_paused(lv_obj_t *spool, bool paused);

#ifdef __cplusplus
}
#endif

#endif /* PS_VIZ_SPOOL_H */
