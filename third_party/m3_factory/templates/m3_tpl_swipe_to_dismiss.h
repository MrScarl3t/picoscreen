/* Purpose: Material 3 row wrapper for a horizontal swipe action or dismissal.
 * Ownership: Caller owns state, context, and callback data. LVGL owns the row and its children.
 * Threading: Create, sync, destroy, and callbacks run on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_core.h provides role colors, density, typography, and spring motion.
 */
#ifndef M3_TPL_SWIPE_TO_DISMISS_H
#define M3_TPL_SWIPE_TO_DISMISS_H

#include "m3_core.h"

typedef struct {
    const char *action_label;
    void (*commit)(void *user);
    void *user;
    bool swipe_right, dismiss, dismissed, disabled;
} m3_tpl_swipe_to_dismiss_cfg_t;

typedef struct {
    lv_obj_t *root, *content, *label;
    const m3_context_t *ctx;
    m3_tpl_swipe_to_dismiss_cfg_t cfg;
    lv_indev_t *pointer;
    lv_point_t origin;
    lv_timer_t *clock;
    m3_spring_t spring;
    uint32_t last_tick;
    float start_travel;
    bool dragging, armed;
} m3_tpl_swipe_to_dismiss_state_t;

/* Add the row's foreground children to state->content. The root defaults to 100% by 72 dp. */
lv_obj_t *m3_tpl_swipe_to_dismiss_create(lv_obj_t *parent, const m3_context_t *ctx,
                                         m3_tpl_swipe_to_dismiss_state_t *state,
                                         const m3_tpl_swipe_to_dismiss_cfg_t *cfg);
/* Sync cancels travel. Set dismissed to false to restore a dismissed row. */
void m3_tpl_swipe_to_dismiss_sync(m3_tpl_swipe_to_dismiss_state_t *state,
                                  const m3_tpl_swipe_to_dismiss_cfg_t *cfg);
void m3_tpl_swipe_to_dismiss_destroy(m3_tpl_swipe_to_dismiss_state_t *state);
void m3_tpl_swipe_to_dismiss_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
