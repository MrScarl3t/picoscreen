/* Purpose: Provide a Material drag grip for sheets and resizable panes.
 * Ownership: Caller owns state and context. LVGL owns the object tree.
 * Threading: Create, sync and destroy on the LVGL thread only.
 * Lifetime: Keep state, context and callback data alive until the root is deleted.
 * Related: m3_tpl_bottom_sheet.c uses the same horizontal grip.
 */
#ifndef M3_TPL_DRAG_HANDLE_H
#define M3_TPL_DRAG_HANDLE_H

#include "m3_core.h"

typedef struct {
    bool horizontal_drag;
    /* Incremental screen-pixel movement. Positive means down or right. */
    void (*drag)(void *user, int32_t delta);
    void *user;
} m3_tpl_drag_handle_cfg_t;

typedef struct {
    lv_obj_t *root, *grip;
    const m3_context_t *ctx;
    m3_tpl_drag_handle_cfg_t cfg;
    lv_indev_t *pointer;
    int32_t last_position;
} m3_tpl_drag_handle_state_t;

/* Zero-initialize state before first use. A NULL callback makes the grip decorative. */
lv_obj_t *m3_tpl_drag_handle_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_drag_handle_state_t *state,
                                    const m3_tpl_drag_handle_cfg_t *cfg);
void m3_tpl_drag_handle_sync(m3_tpl_drag_handle_state_t *state,
                             const m3_tpl_drag_handle_cfg_t *cfg);
void m3_tpl_drag_handle_destroy(m3_tpl_drag_handle_state_t *state);
void m3_tpl_drag_handle_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
