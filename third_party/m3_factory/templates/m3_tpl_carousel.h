/*
 * Purpose: Horizontal Material 3 carousel with draggable, snapping items.
 * Ownership: The caller owns the state, context, and label array.
 * Threading: Create, sync, snap, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the viewport is deleted.
 * Related: m3_core.h provides density, theme, and motion tokens.
 */
#ifndef M3_TPL_CAROUSEL_H
#define M3_TPL_CAROUSEL_H

#include "m3_core.h"

typedef enum {
    M3_CAROUSEL_MULTI_BROWSE,
    M3_CAROUSEL_UNCONTAINED,
    M3_CAROUSEL_HERO
} m3_carousel_variant_t;

typedef struct {
    m3_carousel_variant_t variant;
    const char *const *labels;
    uint32_t count;
    float item_width_dp;
    bool rtl;
} m3_tpl_carousel_cfg_t;

typedef struct m3_carousel_item m3_carousel_item_t;

typedef struct {
    lv_obj_t *root;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_carousel_cfg_t cfg;
    m3_carousel_item_t *items;
    m3_spring_t scroll;
    uint32_t focal;
    uint32_t first_visible, visible_end, pressed_item, last_tick;
    int32_t item_width, small_width, gap, press_x;
    float press_position;
    bool settling, pressed, dragged;
} m3_tpl_carousel_state_t;

lv_obj_t *m3_tpl_carousel_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_carousel_state_t *state, const m3_tpl_carousel_cfg_t *cfg);
void m3_tpl_carousel_sync(m3_tpl_carousel_state_t *state, const m3_tpl_carousel_cfg_t *cfg);
void m3_tpl_carousel_destroy(m3_tpl_carousel_state_t *state);
void m3_tpl_carousel_demo(lv_obj_t *stage, const m3_context_t *ctx);

/* Settle to the nearest item in logical order. Halfway positions select the next item. */
void m3_tpl_carousel_snap(m3_tpl_carousel_state_t *state, float position);

#endif
