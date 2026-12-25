/* Purpose: Present a docked or modal sheet at a logical edge.
 * Ownership: The caller owns state and context. LVGL owns the view hierarchy.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_core.h, m3_tpl_button.h.
 */
#ifndef M3_TPL_SIDE_SHEET_H
#define M3_TPL_SIDE_SHEET_H

#include "m3_core.h"

typedef enum { M3_SIDE_SHEET_DOCKED, M3_SIDE_SHEET_MODAL } m3_side_sheet_variant_t;
typedef enum { M3_SIDE_SHEET_START, M3_SIDE_SHEET_END } m3_side_sheet_edge_t;

typedef struct {
    m3_side_sheet_variant_t variant;
    m3_side_sheet_edge_t edge;
    const char *title;
    void (*dismiss)(void *user);
    void *user;
    bool open, scrim, rtl;
} m3_tpl_side_sheet_cfg_t;

struct m3_side_sheet_input;

typedef struct m3_tpl_side_sheet_state {
    lv_obj_t *root, *barrier, *panel, *header, *title, *close, *content;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_side_sheet_cfg_t cfg;
    m3_spring_t slide;
    m3_ripple_t ripple;
    lv_group_t *modal_group;
    struct m3_side_sheet_input *inputs;
    struct m3_tpl_side_sheet_state *next_modal;
    uint32_t last_tick;
    bool modal_active, moving;
} m3_tpl_side_sheet_state_t;

/* Add body controls to state->content. The owner applies dismissal with sync(). */
lv_obj_t *m3_tpl_side_sheet_create(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_tpl_side_sheet_state_t *state,
                                   const m3_tpl_side_sheet_cfg_t *cfg);
void m3_tpl_side_sheet_sync(m3_tpl_side_sheet_state_t *state, const m3_tpl_side_sheet_cfg_t *cfg);
void m3_tpl_side_sheet_destroy(m3_tpl_side_sheet_state_t *state);
void m3_tpl_side_sheet_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
