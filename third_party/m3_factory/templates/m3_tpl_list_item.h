/*
 * Purpose: Material 3 list rows with optional edge content and activation.
 * Ownership: Callers own state, context, callback data, and image resources.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the row is deleted.
 * Related: m3_core.h provides theme, density, typography, and interaction helpers.
 */
#ifndef M3_TPL_LIST_ITEM_H
#define M3_TPL_LIST_ITEM_H

#include "m3_core.h"

typedef enum {
    M3_LIST_ITEM_ONE_LINE,
    M3_LIST_ITEM_TWO_LINES,
    M3_LIST_ITEM_THREE_LINES
} m3_list_item_lines_t;

typedef enum {
    M3_LIST_ITEM_SLOT_NONE,
    M3_LIST_ITEM_SLOT_ICON,
    M3_LIST_ITEM_SLOT_AVATAR,
    M3_LIST_ITEM_SLOT_IMAGE,
    M3_LIST_ITEM_SLOT_TEXT
} m3_list_item_slot_kind_t;

typedef struct {
    m3_list_item_slot_kind_t kind;
    const char *text;
    const void *image;
    /* Optional Material glyph for icon slots or artwork placeholders. */
    m3_material_symbol_t symbol;
    bool has_symbol;
} m3_list_item_slot_t;

typedef struct {
    m3_list_item_lines_t lines;
    const char *headline;
    const char *supporting;
    m3_list_item_slot_t leading, trailing;
    void (*activate)(void *user);
    void *user;
    bool interactive, selected, disabled;
} m3_tpl_list_item_cfg_t;

typedef struct {
    lv_obj_t *box, *label, *image;
} m3_list_item_slot_view_t;

typedef struct {
    lv_obj_t *root, *face, *row, *text_column, *headline, *supporting;
    m3_list_item_slot_view_t leading, trailing;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_list_item_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t effect;
    lv_color_t ink;
    uint32_t last_tick;
    bool pressed, hover, focused;
} m3_tpl_list_item_state_t;

lv_obj_t *m3_tpl_list_item_create(lv_obj_t *parent, const m3_context_t *ctx,
                                  m3_tpl_list_item_state_t *state,
                                  const m3_tpl_list_item_cfg_t *cfg);
void m3_tpl_list_item_sync(m3_tpl_list_item_state_t *state, const m3_tpl_list_item_cfg_t *cfg);
void m3_tpl_list_item_destroy(m3_tpl_list_item_state_t *state);
void m3_tpl_list_item_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
