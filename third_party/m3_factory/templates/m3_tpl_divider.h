/* Purpose: Draw a decorative horizontal or vertical Material divider.
 * Ownership: The caller owns the state and context.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: The state and context must outlive the divider object.
 * Related: m3_core.h provides density scaling and color roles.
 */
#ifndef M3_TPL_DIVIDER_H
#define M3_TPL_DIVIDER_H

#include "m3_core.h"

typedef struct {
    bool vertical;
    float inset_dp;
} m3_tpl_divider_cfg_t;

typedef struct {
    lv_obj_t *root, *line;
    const m3_context_t *ctx;
    m3_tpl_divider_cfg_t cfg;
} m3_tpl_divider_state_t;

lv_obj_t *m3_tpl_divider_create(lv_obj_t *parent, const m3_context_t *ctx,
                                m3_tpl_divider_state_t *state, const m3_tpl_divider_cfg_t *cfg);
void m3_tpl_divider_sync(m3_tpl_divider_state_t *state, const m3_tpl_divider_cfg_t *cfg);
void m3_tpl_divider_destroy(m3_tpl_divider_state_t *state);
void m3_tpl_divider_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
