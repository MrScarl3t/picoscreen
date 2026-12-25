/* Purpose: Anchor a plain or rich tooltip to an existing LVGL object.
 * Ownership: The caller owns the state, context, anchor and action user data.
 * Threading: Call on the LVGL thread only.
 * Lifetime: Keep state and context alive until destroy or anchor deletion.
 * Related: m3_theme, m3_type, m3_motion and m3_ripple. */
#ifndef M3_TPL_TOOLTIP_H
#define M3_TPL_TOOLTIP_H

#include "m3_core.h"

typedef struct {
    const char *title, *body, *action_label;
    void (*action)(void *user);
    void *user;
    bool rich, prefer_below, caret, focus_ring;
} m3_tpl_tooltip_cfg_t;

typedef struct {
    lv_obj_t *anchor, *root, *face, *title, *body, *action, *action_label;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_tooltip_cfg_t cfg;
    m3_spring_t opacity;
    m3_ripple_t ripple;
    uint32_t last_tick, hover_since, hold_since, leave_since;
    int32_t caret_x, display_width;
    bool below, wanted, moving, hover, focused, held, leaving;
    bool over_panel, action_focused;
} m3_tpl_tooltip_state_t;

/* The parent is the anchor and must accept the desired input events.
 * The popup lives on the display's top layer. Label text is copied on sync. */
lv_obj_t *m3_tpl_tooltip_create(lv_obj_t *parent, const m3_context_t *ctx,
                                m3_tpl_tooltip_state_t *state, const m3_tpl_tooltip_cfg_t *cfg);
void m3_tpl_tooltip_sync(m3_tpl_tooltip_state_t *state, const m3_tpl_tooltip_cfg_t *cfg);
void m3_tpl_tooltip_destroy(m3_tpl_tooltip_state_t *state);
void m3_tpl_tooltip_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
