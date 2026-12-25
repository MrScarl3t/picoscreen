/* Purpose: Material 3 host layout for bars, inset content, FAB, and snackbar.
 * Ownership: Caller owns state and context. LVGL owns the slots and their children.
 * Threading: Create, sync, and destroy on the LVGL thread only.
 * Lifetime: Keep state and context alive until the scaffold or its parent is deleted.
 * Related: m3_core.h, tests/test_scaffold.c, and queue/specs/scaffold.md. */
#ifndef M3_TPL_SCAFFOLD_H
#define M3_TPL_SCAFFOLD_H

#include "m3_core.h"

typedef struct {
    /* Physical insets, in dp, applied inside the space between the bars. */
    float inset_left_dp, inset_top_dp, inset_right_dp, inset_bottom_dp;
    bool scroll_content;
} m3_tpl_scaffold_cfg_t;

typedef struct {
    lv_obj_t *root;
    /* Parent caller-created views here. These five slot parents live with root. */
    lv_obj_t *top_bar, *content, *bottom_bar, *fab, *snackbar;
    /* Internal layout containers and settings. */
    lv_obj_t *body, *overlays;
    const m3_context_t *ctx;
    m3_tpl_scaffold_cfg_t cfg;
} m3_tpl_scaffold_state_t;

lv_obj_t *m3_tpl_scaffold_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_scaffold_state_t *state, const m3_tpl_scaffold_cfg_t *cfg);
void m3_tpl_scaffold_sync(m3_tpl_scaffold_state_t *state, const m3_tpl_scaffold_cfg_t *cfg);
void m3_tpl_scaffold_destroy(m3_tpl_scaffold_state_t *state);
void m3_tpl_scaffold_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
