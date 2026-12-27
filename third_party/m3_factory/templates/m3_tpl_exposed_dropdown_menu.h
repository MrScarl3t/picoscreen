/* Purpose: Material 3 field with an anchored, field-width menu of choices.
 * Ownership: Caller owns state, context, items, and callback data. LVGL owns the objects.
 * Threading: Create, sync, edit, and destroy on the LVGL thread only.
 * Lifetime: Keep state, context, and item data alive until replacement or root deletion.
 * Related: m3_core.h, m3_tpl_menu.h, and tests/test_exposed_dropdown_menu.c.
 */
#ifndef M3_TPL_EXPOSED_DROPDOWN_MENU_H
#define M3_TPL_EXPOSED_DROPDOWN_MENU_H

#include "m3_core.h"

typedef struct {
    uint32_t id;
    const char *label;
    bool disabled;
} m3_tpl_exposed_dropdown_menu_item_t;

typedef struct {
    const char *label, *text;
    const m3_tpl_exposed_dropdown_menu_item_t *items;
    size_t count;
    uint32_t selected_id;
    bool has_selection, editable, disabled, open;
    void (*activate)(void *user, uint32_t id);
    void (*changed)(void *user, const char *text);
    void *user;
} m3_tpl_exposed_dropdown_menu_cfg_t;

typedef struct {
    lv_obj_t *root, *label, *viewport, *value, *caret, *arrow;
    lv_obj_t *overlay, *popup, *highlight;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_exposed_dropdown_menu_cfg_t cfg;
    m3_spring_t open_spring;
    m3_ripple_t anchor_ripple, row_ripple;
    lv_color_t row_ripple_ink;
    uint32_t last_tick;
    bool focused, filtering, above, closing;
} m3_tpl_exposed_dropdown_menu_state_t;

/* Item IDs must be unique. Pass single-line UTF-8 labels and text.
 * Sync copies field label and text. A known selected_id supplies the field value.
 * The live state records open, text, and selection after input. */
lv_obj_t *m3_tpl_exposed_dropdown_menu_create(lv_obj_t *parent, const m3_context_t *ctx,
                                              m3_tpl_exposed_dropdown_menu_state_t *state,
                                              const m3_tpl_exposed_dropdown_menu_cfg_t *cfg);
void m3_tpl_exposed_dropdown_menu_sync(m3_tpl_exposed_dropdown_menu_state_t *state,
                                       const m3_tpl_exposed_dropdown_menu_cfg_t *cfg);
/* Replaces the editable value, filters suggestions, and calls changed on success.
 * The changed callback's text is borrowed for the duration of the callback. */
bool m3_tpl_exposed_dropdown_menu_edit(m3_tpl_exposed_dropdown_menu_state_t *state,
                                       const char *text);
void m3_tpl_exposed_dropdown_menu_destroy(m3_tpl_exposed_dropdown_menu_state_t *state);
void m3_tpl_exposed_dropdown_menu_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
