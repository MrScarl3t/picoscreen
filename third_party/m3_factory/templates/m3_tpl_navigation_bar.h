/* Purpose: Material 3 navigation bar for a set of destinations.
 * Ownership: Caller owns state and context. Item strings are copied by LVGL.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the bar or its parent is deleted.
 * Related: m3_theme, m3_motion, m3_ripple and m3_type.
 */
#ifndef M3_TPL_NAVIGATION_BAR_H
#define M3_TPL_NAVIGATION_BAR_H

#include "m3_core.h"

enum { M3_NAVIGATION_BAR_MAX_ITEMS = 5, M3_NAVIGATION_BAR_NO_SELECTION = -1 };

typedef struct {
    const char *label;
    const char *icon;
    bool disabled;
} m3_tpl_navigation_bar_item_t;

typedef struct {
    /* The icon may be an LVGL symbol or any glyph supported by the icon font. */
    m3_tpl_navigation_bar_item_t items[M3_NAVIGATION_BAR_MAX_ITEMS];
    unsigned count;
    int selected;
    bool tall, horizontal, show_labels;
    void (*activate)(void *user, unsigned index);
    void *user;
} m3_tpl_navigation_bar_cfg_t;

typedef struct {
    lv_obj_t *root, *wash, *icon, *glyph, *label;
    m3_ripple_t ripple;
    m3_spring_t effect;
    m3_material_symbol_t symbol;
    int32_t indicator_x, indicator_y, indicator_width;
    bool hover, focused, pressed, has_symbol;
} m3_tpl_navigation_bar_slot_t;

typedef struct {
    lv_obj_t *root, *indicator;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_navigation_bar_cfg_t cfg;
    m3_tpl_navigation_bar_slot_t slots[M3_NAVIGATION_BAR_MAX_ITEMS];
    m3_spring_t indicator_x, indicator_y, indicator_width;
    uint32_t last_tick;
    bool indicator_ready, ticking;
} m3_tpl_navigation_bar_state_t;

lv_obj_t *m3_tpl_navigation_bar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                       m3_tpl_navigation_bar_state_t *state,
                                       const m3_tpl_navigation_bar_cfg_t *cfg);
void m3_tpl_navigation_bar_sync(m3_tpl_navigation_bar_state_t *state,
                                const m3_tpl_navigation_bar_cfg_t *cfg);
void m3_tpl_navigation_bar_destroy(m3_tpl_navigation_bar_state_t *state);
void m3_tpl_navigation_bar_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
