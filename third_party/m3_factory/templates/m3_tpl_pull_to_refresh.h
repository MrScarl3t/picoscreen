/* Purpose: Add pull-to-refresh to a vertically scrolling viewport.
 * Ownership: Caller owns state and context. LVGL owns the viewport, content and indicator.
 * Threading: Create, sync, destroy and callbacks run on the LVGL thread.
 * Lifetime: Keep state, context and callback data alive until the viewport is deleted.
 * Related: m3_core.h, m3_tpl_loading_indicator.h and tests/test_pull_to_refresh.c.
 */
#ifndef M3_TPL_PULL_TO_REFRESH_H
#define M3_TPL_PULL_TO_REFRESH_H

#include "m3_core.h"

typedef struct {
    /* A committed pull sets refreshing before calling refresh. Report completion with sync. */
    void (*refresh)(void *user);
    void *user;
    /* Return a passive child of parent, or NULL for the built-in indicator. */
    lv_obj_t *(*create_indicator)(lv_obj_t *parent, const m3_context_t *ctx, void *user);
    void *indicator_user;
    bool refreshing, disabled;
} m3_tpl_pull_to_refresh_cfg_t;

typedef struct {
    lv_obj_t *root, *content, *indicator;
    lv_timer_t *clock;
    lv_indev_t *pointer;
    const m3_context_t *ctx;
    m3_tpl_pull_to_refresh_cfg_t cfg;
    lv_point_t origin;
    int32_t travel;
    uint32_t started_at;
    bool dragging, armed, custom_indicator;
    uint8_t *mask;
    uint16_t *scanline;
    lv_image_dsc_t image;
    int32_t mask_size, mask_stride;
} m3_tpl_pull_to_refresh_state_t;

/* Add items to state->content. The viewport takes pointer input over passive content. */
lv_obj_t *m3_tpl_pull_to_refresh_create(lv_obj_t *parent, const m3_context_t *ctx,
                                        m3_tpl_pull_to_refresh_state_t *state,
                                        const m3_tpl_pull_to_refresh_cfg_t *cfg);
/* Finish or start a refresh with cfg->refreshing. Config is copied. */
void m3_tpl_pull_to_refresh_sync(m3_tpl_pull_to_refresh_state_t *state,
                                 const m3_tpl_pull_to_refresh_cfg_t *cfg);
void m3_tpl_pull_to_refresh_destroy(m3_tpl_pull_to_refresh_state_t *state);
void m3_tpl_pull_to_refresh_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
