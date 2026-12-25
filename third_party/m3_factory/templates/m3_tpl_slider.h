/*
 * Purpose: Material 3 continuous and discrete slider.
 * Ownership: The caller owns the state and context. The root owns its children.
 * Threading: Use on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_core.h
 */
#ifndef M3_TPL_SLIDER_H
#define M3_TPL_SLIDER_H

#include "m3_core.h"

typedef struct {
    float min, max, value;
    float step; /* Zero for continuous values. Both endpoints are selectable. */
    void (*change)(float value, void *user);
    void *user;
    bool disabled;
} m3_tpl_slider_cfg_t;

typedef struct {
    lv_obj_t *root, *halo, *handle, *indicator, *label, *start_stop, *end_stop;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_slider_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t handle_width;
    float position, tap_from, tap_target;
    int32_t press_x;
    uint32_t tap_started, last_tick;
    bool pressed, dragging, focused, sliding, ticking;
} m3_tpl_slider_state_t;

lv_obj_t *m3_tpl_slider_create(lv_obj_t *parent, const m3_context_t *ctx,
                               m3_tpl_slider_state_t *state, const m3_tpl_slider_cfg_t *cfg);
void m3_tpl_slider_sync(m3_tpl_slider_state_t *state, const m3_tpl_slider_cfg_t *cfg);
void m3_tpl_slider_destroy(m3_tpl_slider_state_t *state);
void m3_tpl_slider_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
