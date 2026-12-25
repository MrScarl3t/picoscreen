/* Purpose: Draw Material 3 linear and circular progress indicators.
 * Ownership: The caller owns state and context. The indicator owns its timer.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the indicator is deleted.
 * Related: m3_core.h provides density, role colors and motion. */
#ifndef M3_TPL_PROGRESS_H
#define M3_TPL_PROGRESS_H

#include "m3_core.h"

typedef enum { M3_PROGRESS_LINEAR, M3_PROGRESS_CIRCULAR } m3_progress_variant_t;

typedef struct {
    m3_progress_variant_t variant;
    float value;
    bool indeterminate, wavy;
} m3_tpl_progress_cfg_t;

typedef struct {
    lv_obj_t *root;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_progress_cfg_t cfg;
    m3_spring_t value;
    float phase;
    uint32_t last_tick;
    bool demo_owned;
} m3_tpl_progress_state_t;

/* Sample the radial or vertical wave offset in pixels. Phase is in cycles. */
float m3_tpl_progress_offset(float distance, float phase, float wavelength, float amplitude,
                             bool active);

lv_obj_t *m3_tpl_progress_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_progress_state_t *state, const m3_tpl_progress_cfg_t *cfg);
void m3_tpl_progress_sync(m3_tpl_progress_state_t *state, const m3_tpl_progress_cfg_t *cfg);
void m3_tpl_progress_destroy(m3_tpl_progress_state_t *state);
void m3_tpl_progress_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
