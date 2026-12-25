/*
 * Purpose: A clipped, keyboard- and pointer-scrollable Material 3 row viewport.
 * Ownership: The caller owns state and context. Row strings are copied on sync.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the viewport is deleted.
 * Related: m3_core.h provides density, type, motion, and interaction helpers.
 */
#ifndef M3_TPL_SCROLL_FIELD_H
#define M3_TPL_SCROLL_FIELD_H

#include "m3_core.h"

typedef struct {
    const char *const *rows;
    const char *empty_text;
    uint32_t row_count;
    float width_dp, height_dp, row_height_dp;
    bool reveal_row;
    uint32_t row_index;
} m3_tpl_scroll_field_cfg_t;

typedef struct {
    lv_obj_t *root, *content, *empty, *feedback;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_scroll_field_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t settle;
    uint32_t count, cursor, last_tick;
    int32_t row_height, target;
    bool applying, dragging, settling, focused;
} m3_tpl_scroll_field_state_t;

/* A nonpositive width fills the parent. Row and viewport heights are at least 56 dp.
 * Set reveal_row to bring row_index into view on create or sync.
 */
lv_obj_t *m3_tpl_scroll_field_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_scroll_field_state_t *state,
                                     const m3_tpl_scroll_field_cfg_t *cfg);
void m3_tpl_scroll_field_sync(m3_tpl_scroll_field_state_t *state,
                              const m3_tpl_scroll_field_cfg_t *cfg);
void m3_tpl_scroll_field_destroy(m3_tpl_scroll_field_state_t *state);
void m3_tpl_scroll_field_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
