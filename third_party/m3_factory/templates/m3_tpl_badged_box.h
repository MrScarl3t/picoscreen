/* Purpose: Overlay a Material 3 badge on an icon, action or navigation target.
 * Ownership: Caller owns state and context. LVGL owns the wrapper and its children.
 * Threading: Create, sync and destroy on the LVGL thread only.
 * Lifetime: Keep state and context alive until destroy or ancestor deletion. Config is copied.
 * Related: m3_core.h provides density, palette, typography and motion. */
#ifndef M3_TPL_BADGED_BOX_H
#define M3_TPL_BADGED_BOX_H

#include "m3_core.h"

typedef enum { M3_BADGED_BOX_DOT, M3_BADGED_BOX_COUNT } m3_badged_box_variant_t;

typedef struct {
    int32_t width_dp, height_dp;
    m3_badged_box_variant_t variant;
    uint32_t count;
    bool rtl, hidden;
} m3_tpl_badged_box_cfg_t;

typedef struct {
    lv_obj_t *root, *content;
    const m3_context_t *ctx;
    m3_tpl_badged_box_cfg_t cfg;
    lv_obj_t *badge, *label;
    lv_timer_t *clock;
    m3_spring_t effect;
    uint32_t last_tick;
} m3_tpl_badged_box_state_t;

/* Zero-init state. Add target objects under state->content. The wrapper manages
 * content and badge containers. Nonpositive dimensions default to 48 dp. */
lv_obj_t *m3_tpl_badged_box_create(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_tpl_badged_box_state_t *state,
                                   const m3_tpl_badged_box_cfg_t *cfg);
void m3_tpl_badged_box_sync(m3_tpl_badged_box_state_t *state, const m3_tpl_badged_box_cfg_t *cfg);
void m3_tpl_badged_box_destroy(m3_tpl_badged_box_state_t *state);
void m3_tpl_badged_box_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
