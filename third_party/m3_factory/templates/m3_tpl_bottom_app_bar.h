/*
 * Purpose: Material 3 bottom app bar with actions, a FAB, and scroll behavior.
 * Ownership: The caller owns the state and context; LVGL owns the objects.
 * Threading: Create, update, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the bar or its parent is deleted.
 * Related: m3_tpl_button and m3_core.
 */
#ifndef M3_TPL_BOTTOM_APP_BAR_H
#define M3_TPL_BOTTOM_APP_BAR_H

#include "m3_core.h"

enum { M3_BOTTOM_APP_BAR_MAX_ACTIONS = 4 };

typedef enum {
    M3_BOTTOM_APP_BAR_FIXED,
    M3_BOTTOM_APP_BAR_ENTER_ALWAYS
} m3_bottom_app_bar_behavior_t;

typedef struct {
    void (*draw_icon)(lv_layer_t *layer, const lv_area_t *bounds, m3_density_t density,
                      lv_color_t color);
    void (*activate)(void *user);
    void *user;
    bool disabled;
    /* Optional Material glyph; drawn instead of draw_icon when has_symbol is true. */
    m3_material_symbol_t symbol;
    bool has_symbol;
} m3_bottom_app_bar_action_t;

typedef struct {
    m3_bottom_app_bar_behavior_t behavior;
    m3_bottom_app_bar_action_t actions[M3_BOTTOM_APP_BAR_MAX_ACTIONS];
    unsigned action_count;
    m3_bottom_app_bar_action_t fab;
    bool has_fab, elevated;
} m3_tpl_bottom_app_bar_cfg_t;

struct m3_tpl_bottom_app_bar_state;

typedef struct {
    struct m3_tpl_bottom_app_bar_state *owner;
    lv_obj_t *obj;
    lv_obj_t *icon;
    m3_ripple_t ripple;
    unsigned index;
    bool fab;
} m3_bottom_app_bar_target_t;

typedef struct m3_tpl_bottom_app_bar_state {
    lv_obj_t *root, *surface;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_bottom_app_bar_cfg_t cfg;
    m3_bottom_app_bar_target_t actions[M3_BOTTOM_APP_BAR_MAX_ACTIONS], fab;
    m3_spring_t offset;
    uint32_t last_tick;
} m3_tpl_bottom_app_bar_state_t;

lv_obj_t *m3_tpl_bottom_app_bar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                       m3_tpl_bottom_app_bar_state_t *state,
                                       const m3_tpl_bottom_app_bar_cfg_t *cfg);
void m3_tpl_bottom_app_bar_sync(m3_tpl_bottom_app_bar_state_t *state,
                                const m3_tpl_bottom_app_bar_cfg_t *cfg);
void m3_tpl_bottom_app_bar_destroy(m3_tpl_bottom_app_bar_state_t *state);
void m3_tpl_bottom_app_bar_demo(lv_obj_t *stage, const m3_context_t *ctx);

/* Pass consumed content scroll in dp. Positive deltas hide an enter-always bar. */
void m3_tpl_bottom_app_bar_scroll(m3_tpl_bottom_app_bar_state_t *state, float delta_dp);

#endif
