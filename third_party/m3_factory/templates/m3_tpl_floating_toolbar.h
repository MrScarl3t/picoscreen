/* Purpose: Material 3 floating and docked action toolbars.
 * Ownership: Caller owns state and context. The toolbar owns its LVGL children.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the toolbar or its parent is deleted.
 * Related: m3_core.h provides the color, density, typography, and motion tokens.
 */
#ifndef M3_TPL_FLOATING_TOOLBAR_H
#define M3_TPL_FLOATING_TOOLBAR_H
#include "m3_core.h"

typedef enum {
    M3_FLOATING_TOOLBAR_STANDARD,
    M3_FLOATING_TOOLBAR_VIBRANT
} m3_floating_toolbar_variant_t;

typedef struct {
    const char *label;
    void (*activate)(void *user);
    void *user;
    m3_material_symbol_t symbol;
    bool has_symbol;
} m3_floating_toolbar_action_t;

/* Action descriptors and label strings are read only during create or sync.
 * In collapsed mode, the FAB remains visible, or the first action if there is no FAB.
 */
typedef struct {
    m3_floating_toolbar_variant_t variant;
    const m3_floating_toolbar_action_t *actions;
    size_t action_count;
    const m3_floating_toolbar_action_t *fab;
    bool vertical, collapsed, docked, hidden;
} m3_tpl_floating_toolbar_cfg_t;

typedef struct m3_floating_toolbar_item m3_floating_toolbar_item_t;

typedef struct {
    lv_obj_t *root, *bar, *fab;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_floating_toolbar_item_t *items;
    lv_event_dsc_t *size_event, *parent_size_event;
    size_t action_count;
    m3_spring_t expansion, visibility;
    uint32_t last_tick;
    bool vertical, docked, has_fab, resizing;
} m3_tpl_floating_toolbar_state_t;

lv_obj_t *m3_tpl_floating_toolbar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                         m3_tpl_floating_toolbar_state_t *state,
                                         const m3_tpl_floating_toolbar_cfg_t *cfg);
void m3_tpl_floating_toolbar_sync(m3_tpl_floating_toolbar_state_t *state,
                                  const m3_tpl_floating_toolbar_cfg_t *cfg);
void m3_tpl_floating_toolbar_destroy(m3_tpl_floating_toolbar_state_t *state);
void m3_tpl_floating_toolbar_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
