/*
 * Purpose: Material 3 navigation rail with collapsed and expanded layouts.
 * Ownership: The caller owns the state, context, item data, and optional focus group.
 * Threading: Create, sync, destroy, and callbacks run on the LVGL thread.
 * Lifetime: Keep borrowed data alive while configured. Parent deletion clears the state.
 * Related: m3_core.h provides density, typography, motion, and interaction helpers.
 */
#ifndef M3_TPL_NAVIGATION_RAIL_H
#define M3_TPL_NAVIGATION_RAIL_H

#include "m3_core.h"

#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *label;
    const char *icon;
    bool disabled;
} m3_navigation_rail_item_t;

typedef struct {
    const m3_navigation_rail_item_t *items;
    size_t item_count;
    size_t selected; /* Use SIZE_MAX for no selection. */
    const char *header;
    const char *fab_label;
    const char *fab_icon;
    lv_group_t *group; /* NULL uses the LVGL default group, when present. */
    void (*activate)(size_t index, void *user);
    void (*fab_activate)(void *user);
    void (*expanded_changed)(bool expanded, void *user);
    void *user;
    float expanded_width_dp; /* Zero uses 256 dp. Other values are limited to 220 to 360 dp. */
    bool narrow;
    bool expanded;
    bool modal;
} m3_tpl_navigation_rail_cfg_t;

struct m3_navigation_rail_control;

typedef struct {
    lv_obj_t *root, *scrim, *panel, *destinations;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_navigation_rail_cfg_t cfg;
    struct m3_navigation_rail_control *controls;
    m3_spring_t width;
    lv_event_dsc_t *size_event;
    uint32_t last_tick;
    bool wide, overlay, clock_running, relayouting;
} m3_tpl_navigation_rail_state_t;

lv_obj_t *m3_tpl_navigation_rail_create(lv_obj_t *parent, const m3_context_t *ctx,
                                        m3_tpl_navigation_rail_state_t *state,
                                        const m3_tpl_navigation_rail_cfg_t *cfg);
void m3_tpl_navigation_rail_sync(m3_tpl_navigation_rail_state_t *state,
                                 const m3_tpl_navigation_rail_cfg_t *cfg);
void m3_tpl_navigation_rail_destroy(m3_tpl_navigation_rail_state_t *state);
void m3_tpl_navigation_rail_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
