/* Purpose: Cover a parent with a modal Material scrim.
 * Ownership: The caller owns the state and context.
 * Threading: Call from the LVGL thread.
 * Lifetime: The parent owns the object; state and context must outlive it.
 * Related: m3_core.h.
 */
#ifndef M3_TPL_SCRIM_H
#define M3_TPL_SCRIM_H
#include "m3_core.h"

typedef struct {
    bool visible;
    bool dismissible;
    void (*dismiss)(void *user);
    void *user;
} m3_tpl_scrim_cfg_t;

typedef struct {
    lv_obj_t *root;
    lv_obj_t *parent;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_scrim_cfg_t cfg;
    m3_spring_t alpha;
    lv_area_t bounds;
    uint32_t last_tick;
    bool bounds_valid;
} m3_tpl_scrim_state_t;

lv_obj_t *m3_tpl_scrim_create(lv_obj_t *parent, const m3_context_t *ctx,
                              m3_tpl_scrim_state_t *state, const m3_tpl_scrim_cfg_t *cfg);
void m3_tpl_scrim_sync(m3_tpl_scrim_state_t *state, const m3_tpl_scrim_cfg_t *cfg);
void m3_tpl_scrim_destroy(m3_tpl_scrim_state_t *state);
void m3_tpl_scrim_demo(lv_obj_t *stage, const m3_context_t *ctx);
#endif
