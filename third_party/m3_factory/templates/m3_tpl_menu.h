/* Purpose: Anchored Material 3 menus with grouped, scrollable items.
 * Ownership: Caller owns state, context, anchor, and configuration data.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: The menu belongs to parent. Item text is copied on sync.
 * Related: m3_theme, m3_motion, m3_ripple, and m3_type. */
#ifndef M3_TPL_MENU_H
#define M3_TPL_MENU_H

#include "m3_core.h"

typedef enum { M3_MENU_STANDARD, M3_MENU_SEGMENTED, M3_MENU_EXPOSED } m3_menu_variant_t;

typedef struct {
    uint32_t id, group;
    const char *label, *leading, *trailing;
    bool disabled, checked;
    m3_material_symbol_t leading_symbol, trailing_symbol;
    bool leading_has_symbol, trailing_has_symbol;
} m3_menu_item_t;

typedef struct {
    m3_menu_variant_t variant;
    lv_obj_t *anchor;
    const m3_menu_item_t *items;
    size_t count;
    void (*activate)(void *user, uint32_t id);
    void *user;
    bool open;
} m3_tpl_menu_cfg_t;

typedef struct m3_menu_row m3_menu_row_t;

typedef struct {
    lv_obj_t *root, *anchor, *overlay, *popup;
    lv_event_dsc_t *anchor_event, *overlay_size_event;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_menu_cfg_t cfg;
    m3_menu_row_t *first, *last, *focused;
    m3_spring_t spatial, effects;
    int64_t content_height;
    uint32_t last_tick;
    bool above, relayouting;
} m3_tpl_menu_state_t;

/* A null anchor uses parent. The anchor must be clickable to toggle by pointer.
 * Adjacent items with the same group form one group. Optional icons are glyph strings.
 * Sync applies open as the requested visibility. Dismissal updates state->cfg.open. */
lv_obj_t *m3_tpl_menu_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_menu_state_t *state,
                             const m3_tpl_menu_cfg_t *cfg);
void m3_tpl_menu_sync(m3_tpl_menu_state_t *state, const m3_tpl_menu_cfg_t *cfg);
void m3_tpl_menu_destroy(m3_tpl_menu_state_t *state);
void m3_tpl_menu_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
