/* Purpose: Material 3 primary and secondary tab rows.
 * Ownership: The caller owns the state and supplies the items and context.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until root deletion; keep icon sources alive while set.
 * Related: m3_core.h, m3_tpl_button.h.
 */
#ifndef M3_TPL_TABS_H
#define M3_TPL_TABS_H

#include "m3_core.h"
#include <stddef.h>

typedef enum { M3_TABS_PRIMARY, M3_TABS_SECONDARY } m3_tabs_variant_t;

typedef struct {
    const char *label;
    const void *icon;
    bool disabled;
} m3_tabs_item_t;

#define M3_TABS_NO_SELECTION SIZE_MAX

typedef struct {
    m3_tabs_variant_t variant;
    const m3_tabs_item_t *items;
    size_t count;
    size_t selected;
    void (*select)(size_t index, void *user);
    void *user;
    bool scrollable;
} m3_tpl_tabs_cfg_t;

typedef struct m3_tabs_entry m3_tabs_entry_t;

typedef struct {
    lv_obj_t *root, *rail, *divider, *indicator, *mark, *hint, *hint_icon;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_tabs_cfg_t cfg;
    m3_tabs_entry_t *entries;
    m3_spring_t start, end;
    int32_t viewport, height;
    uint32_t last_tick;
    bool layout_dirty, indicator_ready, ticking;
} m3_tpl_tabs_state_t;

lv_obj_t *m3_tpl_tabs_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_tabs_state_t *state,
                             const m3_tpl_tabs_cfg_t *cfg);
void m3_tpl_tabs_sync(m3_tpl_tabs_state_t *state, const m3_tpl_tabs_cfg_t *cfg);
void m3_tpl_tabs_destroy(m3_tpl_tabs_state_t *state);
void m3_tpl_tabs_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
