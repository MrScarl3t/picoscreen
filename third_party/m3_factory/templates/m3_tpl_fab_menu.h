/* Purpose: Present a floating action button menu with labeled actions.
 * Ownership: The caller owns the state and configuration data.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep the context, action labels and image sources alive while in use.
 * Related: m3_core supplies theme, typography, motion and interaction helpers. */
#ifndef M3_TPL_FAB_MENU_H
#define M3_TPL_FAB_MENU_H

#include "m3_core.h"

typedef struct {
    const char *label;
    const void *icon;
    void (*activate)(void *user);
    void *user;
    bool disabled;
    m3_material_symbol_t symbol;
    bool has_symbol;
} m3_tpl_fab_menu_action_t;

typedef struct {
    const m3_tpl_fab_menu_action_t *actions;
    size_t action_count;
    void (*open_changed)(void *user, bool open);
    void *user;
    bool open;
    bool align_end;
} m3_tpl_fab_menu_cfg_t;

typedef struct m3_tpl_fab_menu_row m3_tpl_fab_menu_row_t;

typedef struct {
    lv_obj_t *root, *close, *close_icon, *overlay, *outside[4];
    lv_timer_t *clock;
    lv_event_dsc_t *size_event, *overlay_size_event;
    const m3_context_t *ctx;
    m3_tpl_fab_menu_cfg_t cfg;
    m3_tpl_fab_menu_row_t *rows;
    m3_spring_t spatial, effects;
    m3_ripple_t close_ripple;
    m3_material_symbol_t close_symbol;
    uint32_t last_tick;
    bool relayouting;
} m3_tpl_fab_menu_state_t;

lv_obj_t *m3_tpl_fab_menu_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_fab_menu_state_t *state, const m3_tpl_fab_menu_cfg_t *cfg);
void m3_tpl_fab_menu_sync(m3_tpl_fab_menu_state_t *state, const m3_tpl_fab_menu_cfg_t *cfg);
void m3_tpl_fab_menu_destroy(m3_tpl_fab_menu_state_t *state);
void m3_tpl_fab_menu_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
