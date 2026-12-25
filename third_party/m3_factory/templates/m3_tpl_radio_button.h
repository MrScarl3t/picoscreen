/* Purpose: Material 3 radio control with optional exclusive selection.
 * Ownership: The caller owns the state, context and optional selection group.
 * Threading: Create, sync, select and destroy on the LVGL thread.
 * Lifetime: Keep caller-owned data alive until the control is deleted.
 * Related: m3_core theme, density, motion and ripple helpers. */
#ifndef M3_TPL_RADIO_BUTTON_H
#define M3_TPL_RADIO_BUTTON_H

#include "m3_core.h"

struct m3_tpl_radio_button_state;

/* Zero-initialize before use. The controls maintain the selected member. */
typedef struct {
    struct m3_tpl_radio_button_state *selected;
} m3_radio_group_t;

typedef struct {
    m3_radio_group_t *group;
    void (*activate)(void *user);
    void *user;
    bool selected, disabled;
} m3_tpl_radio_button_cfg_t;

typedef struct m3_tpl_radio_button_state {
    lv_obj_t *root, *layer, *ring, *dot;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_radio_button_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t selection;
    uint32_t last_tick;
    bool pressed, hover, focused, ticking;
} m3_tpl_radio_button_state_t;

lv_obj_t *m3_tpl_radio_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_radio_button_state_t *state,
                                     const m3_tpl_radio_button_cfg_t *cfg);
void m3_tpl_radio_button_sync(m3_tpl_radio_button_state_t *state,
                              const m3_tpl_radio_button_cfg_t *cfg);
void m3_tpl_radio_button_destroy(m3_tpl_radio_button_state_t *state);
void m3_tpl_radio_button_demo(lv_obj_t *stage, const m3_context_t *ctx);

/* Select an enabled control and notify activate only when the choice changes. */
bool m3_tpl_radio_button_select(m3_tpl_radio_button_state_t *state);

#endif
