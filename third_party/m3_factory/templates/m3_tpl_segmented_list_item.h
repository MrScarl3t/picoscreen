/* Purpose: Build a Material 3 segmented list row.
 * Ownership: The caller owns the state and context.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_theme, m3_motion, m3_ripple and m3_type. */
#ifndef M3_TPL_SEGMENTED_LIST_ITEM_H
#define M3_TPL_SEGMENTED_LIST_ITEM_H

#include "m3_core.h"

typedef enum {
    M3_SEGMENTED_LIST_ITEM_SINGLE,
    M3_SEGMENTED_LIST_ITEM_FIRST,
    M3_SEGMENTED_LIST_ITEM_MIDDLE,
    M3_SEGMENTED_LIST_ITEM_LAST
} m3_segmented_list_item_position_t;

typedef enum {
    M3_SEGMENTED_LIST_ITEM_56,
    M3_SEGMENTED_LIST_ITEM_72,
    M3_SEGMENTED_LIST_ITEM_88
} m3_segmented_list_item_size_t;

typedef struct {
    m3_segmented_list_item_position_t position;
    m3_segmented_list_item_size_t size;
    const char *label;
    const void *icon;
    void (*activate)(uint32_t row_id, void *user);
    void *user;
    uint32_t row_id;
    bool interactive, selected, disabled;
    /* Optional Material glyph drawn instead of icon when has_symbol is true. */
    m3_material_symbol_t symbol;
    bool has_symbol;
} m3_tpl_segmented_list_item_cfg_t;

typedef struct {
    lv_obj_t *root, *hit, *face, *row, *icon, *label;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_segmented_list_item_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t corner;
    lv_color_t ink;
    uint32_t last_tick;
    bool pressed, hover, focused, ticking;
} m3_tpl_segmented_list_item_state_t;

/* Stack roots in a zero-gap flex column. First and middle rows include their trailing gap. */
lv_obj_t *m3_tpl_segmented_list_item_create(lv_obj_t *parent, const m3_context_t *ctx,
                                            m3_tpl_segmented_list_item_state_t *state,
                                            const m3_tpl_segmented_list_item_cfg_t *cfg);
void m3_tpl_segmented_list_item_sync(m3_tpl_segmented_list_item_state_t *state,
                                     const m3_tpl_segmented_list_item_cfg_t *cfg);
void m3_tpl_segmented_list_item_destroy(m3_tpl_segmented_list_item_state_t *state);
void m3_tpl_segmented_list_item_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
