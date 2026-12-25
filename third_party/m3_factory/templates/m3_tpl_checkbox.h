/*
 * Purpose: Material 3 checkbox with unchecked, checked, and indeterminate marks.
 * Ownership: The caller owns the state and configuration callback data.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: Keep the context and state alive until the root is deleted.
 * Related: m3_core.h provides density, roles, typography, and interaction effects.
 */
#ifndef M3_TPL_CHECKBOX_H
#define M3_TPL_CHECKBOX_H

#include "m3_core.h"

typedef enum {
    M3_CHECKBOX_UNCHECKED,
    M3_CHECKBOX_CHECKED,
    M3_CHECKBOX_INDETERMINATE
} m3_checkbox_value_t;

typedef struct {
    m3_checkbox_value_t value;
    const char *label;
    void (*change)(m3_checkbox_value_t value, void *user);
    void *user;
    bool disabled, tristate;
} m3_tpl_checkbox_cfg_t;

typedef struct {
    lv_obj_t *root, *target, *layer, *box, *label;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_checkbox_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t check, dash;
    lv_point_t check_points[3], dash_points[2];
    uint32_t last_tick;
    bool pressed, hover, focused;
} m3_tpl_checkbox_state_t;

lv_obj_t *m3_tpl_checkbox_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_checkbox_state_t *state, const m3_tpl_checkbox_cfg_t *cfg);
void m3_tpl_checkbox_sync(m3_tpl_checkbox_state_t *state, const m3_tpl_checkbox_cfg_t *cfg);
void m3_tpl_checkbox_destroy(m3_tpl_checkbox_state_t *state);
void m3_tpl_checkbox_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
