/* Purpose: Render an outlined Material 3 segmented button.
 * Ownership: Callers own state and supply labels and image sources.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state, context and image sources alive while in use.
 * Related: m3_core.h and m3_tpl_button.h.
 */
#ifndef M3_TPL_SEGMENTED_BUTTON_H
#define M3_TPL_SEGMENTED_BUTTON_H

#include "m3_core.h"

enum { M3_SEGMENTED_BUTTON_MAX_ITEMS = 8 };

typedef struct {
    const char *label;
    const void *icon;
    bool disabled;
} m3_segmented_button_item_t;

typedef struct {
    m3_segmented_button_item_t items[M3_SEGMENTED_BUTTON_MAX_ITEMS];
    size_t count;
    uint32_t selected;
    /* Zero uses 96 dp. Explicit widths have a 48 dp minimum. */
    uint16_t segment_width_dp;
    bool multiple;
    /* Called on user changes with the resulting selection bitmask. */
    void (*change)(uint32_t selected, void *user);
    void *user;
} m3_tpl_segmented_button_cfg_t;

typedef struct {
    struct m3_tpl_segmented_button_state *owner;
    size_t index;
    lv_obj_t *touch, *face, *clip, *focus, *slot, *icon, *mark, *label;
    m3_ripple_t ripple;
    m3_spring_t corner, effects;
    lv_color_t fill, ink, stroke;
    lv_border_side_t border_sides;
    int32_t width;
    bool hovered, focused, pressed;
} m3_segmented_button_segment_t;

typedef struct m3_tpl_segmented_button_state {
    lv_obj_t *root;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_segmented_button_cfg_t cfg;
    m3_segmented_button_segment_t segments[M3_SEGMENTED_BUTTON_MAX_ITEMS];
    int32_t outline;
    uint32_t last_tick;
    bool running;
} m3_tpl_segmented_button_state_t;

lv_obj_t *m3_tpl_segmented_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                         m3_tpl_segmented_button_state_t *state,
                                         const m3_tpl_segmented_button_cfg_t *cfg);
void m3_tpl_segmented_button_sync(m3_tpl_segmented_button_state_t *state,
                                  const m3_tpl_segmented_button_cfg_t *cfg);
void m3_tpl_segmented_button_destroy(m3_tpl_segmented_button_state_t *state);
void m3_tpl_segmented_button_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
