/*
 * Purpose: Material 3 switch with tap and drag interaction.
 * Ownership: The caller owns state and context. Configuration is copied.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_theme, m3_motion and m3_ripple.
 */
#ifndef M3_TPL_SWITCH_H
#define M3_TPL_SWITCH_H

#include "m3_core.h"

typedef struct {
    bool checked, show_icon, disabled;
    void (*change)(bool checked, void *user);
    void *user;
} m3_tpl_switch_cfg_t;

typedef struct {
    lv_obj_t *root, *track, *effect, *thumb;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_switch_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t position, diameter, layer;
    uint32_t last_tick;
    int32_t press_x;
    float press_position;
    bool pressed, dragging, focused;
} m3_tpl_switch_state_t;

lv_obj_t *m3_tpl_switch_create(lv_obj_t *parent, const m3_context_t *ctx,
                               m3_tpl_switch_state_t *state, const m3_tpl_switch_cfg_t *cfg);
void m3_tpl_switch_sync(m3_tpl_switch_state_t *state, const m3_tpl_switch_cfg_t *cfg);
void m3_tpl_switch_destroy(m3_tpl_switch_state_t *state);
void m3_tpl_switch_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
