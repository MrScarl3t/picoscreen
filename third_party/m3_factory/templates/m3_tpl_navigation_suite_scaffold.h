/* Purpose: Material 3 scaffold that adapts navigation to the display width.
 * Ownership: Caller owns state and context. LVGL owns the tree and copies destination strings.
 * Threading: Create, sync and destroy on the LVGL thread only.
 * Lifetime: Keep state and context alive until the root or its parent is deleted.
 * Related: m3_core.h, m3_window_class and m3_tpl_navigation_bar.
 */
#ifndef M3_TPL_NAVIGATION_SUITE_SCAFFOLD_H
#define M3_TPL_NAVIGATION_SUITE_SCAFFOLD_H

#include "m3_core.h"

enum { M3_NAVIGATION_SUITE_MAX_ITEMS = 5, M3_NAVIGATION_SUITE_NO_SELECTION = -1 };

typedef struct {
    const char *label;
    const char *icon;
    bool disabled;
} m3_tpl_navigation_suite_scaffold_item_t;

typedef struct {
    m3_tpl_navigation_suite_scaffold_item_t items[M3_NAVIGATION_SUITE_MAX_ITEMS];
    unsigned count;
    int selected;
    void (*activate)(void *user, unsigned index);
    void *user;
} m3_tpl_navigation_suite_scaffold_cfg_t;

typedef struct {
    lv_obj_t *root, *indicator, *icon, *glyph, *label;
    m3_material_symbol_t symbol;
    bool enabled, has_icon, has_label, has_symbol;
    bool pressed, hovered, focused;
} m3_tpl_navigation_suite_scaffold_slot_t;

typedef struct {
    lv_obj_t *root, *navigation;
    /* Parent application views here. This host is stable across display classes. */
    lv_obj_t *content;
    const m3_context_t *ctx;
    lv_event_dsc_t *resolution_event;
    m3_window_t window_class;
    unsigned count;
    int selected;
    void (*activate)(void *user, unsigned index);
    void *user;
    m3_tpl_navigation_suite_scaffold_slot_t slots[M3_NAVIGATION_SUITE_MAX_ITEMS];
} m3_tpl_navigation_suite_scaffold_state_t;

lv_obj_t *
m3_tpl_navigation_suite_scaffold_create(lv_obj_t *parent, const m3_context_t *ctx,
                                        m3_tpl_navigation_suite_scaffold_state_t *state,
                                        const m3_tpl_navigation_suite_scaffold_cfg_t *cfg);
void m3_tpl_navigation_suite_scaffold_sync(m3_tpl_navigation_suite_scaffold_state_t *state,
                                           const m3_tpl_navigation_suite_scaffold_cfg_t *cfg);
void m3_tpl_navigation_suite_scaffold_destroy(m3_tpl_navigation_suite_scaffold_state_t *state);
void m3_tpl_navigation_suite_scaffold_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
