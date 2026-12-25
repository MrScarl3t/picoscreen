/* Purpose: Wrap arbitrary LVGL content in a Material 3 surface.
 * Ownership: The caller owns state and context; configuration is copied.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: State and context must outlive the root; root deletion clears state.
 * Related: m3_box and m3_tpl_card. */
#ifndef M3_TPL_SURFACE_H
#define M3_TPL_SURFACE_H

#include "m3_core.h"

typedef enum {
    M3_SURFACE_BASE,
    M3_SURFACE_CONTAINER_LOWEST,
    M3_SURFACE_CONTAINER_LOW,
    M3_SURFACE_CONTAINER,
    M3_SURFACE_CONTAINER_HIGH,
    M3_SURFACE_CONTAINER_HIGHEST,
} m3_surface_tone_t;

typedef struct {
    m3_surface_tone_t tone;
    int32_t elevation;
    int32_t radius_dp;
    int32_t padding_dp;
    bool outlined;
} m3_tpl_surface_cfg_t;

typedef struct {
    lv_obj_t *root;
    const m3_context_t *ctx;
    m3_tpl_surface_cfg_t cfg;
} m3_tpl_surface_state_t;

/* Use unused state on create. Parent content directly to the returned root. */
lv_obj_t *m3_tpl_surface_create(lv_obj_t *parent, const m3_context_t *ctx,
                                m3_tpl_surface_state_t *state, const m3_tpl_surface_cfg_t *cfg);
void m3_tpl_surface_sync(m3_tpl_surface_state_t *state, const m3_tpl_surface_cfg_t *cfg);
void m3_tpl_surface_destroy(m3_tpl_surface_state_t *state);
void m3_tpl_surface_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
