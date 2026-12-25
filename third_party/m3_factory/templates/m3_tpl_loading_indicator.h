/*
 * Purpose: Render an indeterminate Material 3 loading indicator.
 * Ownership: The caller owns the state and context.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_core.h provides shape, motion, density and color tokens.
 */
#ifndef M3_TPL_LOADING_INDICATOR_H
#define M3_TPL_LOADING_INDICATOR_H

#include "m3_core.h"

typedef enum {
    M3_LOADING_INDICATOR_PLAIN,
    M3_LOADING_INDICATOR_CONTAINED
} m3_loading_indicator_variant_t;

typedef struct {
    m3_loading_indicator_variant_t variant;
    bool reduced_motion;
} m3_tpl_loading_indicator_cfg_t;

typedef struct {
    lv_obj_t *root;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_loading_indicator_cfg_t cfg;
    lv_point_precise_t points[M3_SHAPE_POINTS];
    uint32_t last_tick, phase;
    float rotation_cos, rotation_sin;
    uint8_t *mask;
    uint16_t *scanline;
    lv_image_dsc_t image;
    int32_t mask_size, mask_stride;
} m3_tpl_loading_indicator_state_t;

lv_obj_t *m3_tpl_loading_indicator_create(lv_obj_t *parent, const m3_context_t *ctx,
                                          m3_tpl_loading_indicator_state_t *state,
                                          const m3_tpl_loading_indicator_cfg_t *cfg);
void m3_tpl_loading_indicator_sync(m3_tpl_loading_indicator_state_t *state,
                                   const m3_tpl_loading_indicator_cfg_t *cfg);
void m3_tpl_loading_indicator_destroy(m3_tpl_loading_indicator_state_t *state);
void m3_tpl_loading_indicator_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
