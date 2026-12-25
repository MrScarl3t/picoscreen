/*
 * Purpose: Material 3 modal, dismissible and permanent navigation drawers.
 * Ownership: The caller owns state, context and the borrowed item array and strings.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until root deletion and items valid until the next sync.
 * Related: m3_core.h provides density, color, typography and motion tokens.
 */
#ifndef M3_TPL_NAVIGATION_DRAWER_H
#define M3_TPL_NAVIGATION_DRAWER_H

#include "m3_core.h"

#include <stddef.h>

typedef enum {
    M3_NAVIGATION_DRAWER_MODAL,
    M3_NAVIGATION_DRAWER_DISMISSIBLE,
    M3_NAVIGATION_DRAWER_PERMANENT
} m3_navigation_drawer_variant_t;

typedef struct {
    const char *label;
    const char *icon; /* Optional symbol glyph. */
    bool disabled;
} m3_navigation_drawer_item_t;

typedef struct {
    m3_navigation_drawer_variant_t variant;
    const m3_navigation_drawer_item_t *items;
    size_t item_count, selected; /* Use SIZE_MAX for no selection. */
    int32_t width_dp;            /* Zero uses the 360 dp maximum. */
    bool open, rtl, edge_gesture;
    void (*select)(size_t index, void *user);
    void (*open_changed)(bool open, void *user);
    void *user;
} m3_tpl_navigation_drawer_cfg_t;

typedef struct m3_navigation_drawer_row m3_navigation_drawer_row_t;

typedef struct {
    lv_obj_t *root, *content, *scrim, *panel, *leading_fill, *list;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_navigation_drawer_cfg_t cfg;
    m3_navigation_drawer_row_t *rows;
    size_t row_count;
    m3_spring_t spatial, effects;
    lv_indev_t *pointer;
    lv_point_t gesture_start;
    uint32_t last_tick;
    int32_t panel_width;
    bool interactive, tracking, gesture_opening;
} m3_tpl_navigation_drawer_state_t;

/* Place the page in state->content to reserve drawer space in standard variants. */
lv_obj_t *m3_tpl_navigation_drawer_create(lv_obj_t *parent, const m3_context_t *ctx,
                                          m3_tpl_navigation_drawer_state_t *state,
                                          const m3_tpl_navigation_drawer_cfg_t *cfg);
void m3_tpl_navigation_drawer_sync(m3_tpl_navigation_drawer_state_t *state,
                                   const m3_tpl_navigation_drawer_cfg_t *cfg);
void m3_tpl_navigation_drawer_destroy(m3_tpl_navigation_drawer_state_t *state);
void m3_tpl_navigation_drawer_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
