/* Purpose: Material 3 status badges with optional top-trailing anchoring.
 * Ownership: Caller owns state and context. Each sync copies the configuration.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until destroy or parent deletion.
 * Related: m3_core.h provides density, typography, palette and motion. */
#ifndef M3_TPL_BADGE_H
#define M3_TPL_BADGE_H

#include "m3_core.h"

typedef enum { M3_BADGE_DOT, M3_BADGE_COUNT } m3_badge_variant_t;

typedef struct {
    m3_badge_variant_t variant;
    uint32_t count;
    bool anchored;
    bool rtl;
} m3_tpl_badge_cfg_t;

typedef struct {
    lv_obj_t *root, *label;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_badge_cfg_t cfg;
    m3_spring_t effect;
    uint32_t last_tick;
} m3_tpl_badge_state_t;

/* An anchored badge uses parent as its anchor and enables overflow on it. */
lv_obj_t *m3_tpl_badge_create(lv_obj_t *parent, const m3_context_t *ctx,
                              m3_tpl_badge_state_t *state, const m3_tpl_badge_cfg_t *cfg);
void m3_tpl_badge_sync(m3_tpl_badge_state_t *state, const m3_tpl_badge_cfg_t *cfg);
void m3_tpl_badge_destroy(m3_tpl_badge_state_t *state);
void m3_tpl_badge_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
