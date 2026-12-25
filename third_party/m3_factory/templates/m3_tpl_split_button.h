/* Purpose: Render a Material 3 split button with a primary action and a menu toggle.
 * Ownership: The caller owns state, context, callback data, and any icon source.
 * Threading: Call from the LVGL thread.
 * Lifetime: Keep state and context alive until destroy or parent deletion.
 * Related: m3_core.h.
 */
#ifndef M3_TPL_SPLIT_BUTTON_H
#define M3_TPL_SPLIT_BUTTON_H

#include "m3_core.h"

typedef enum {
    M3_SPLIT_BUTTON_FILLED,
    M3_SPLIT_BUTTON_TONAL,
    M3_SPLIT_BUTTON_OUTLINED,
    M3_SPLIT_BUTTON_ELEVATED
} m3_split_button_variant_t;

typedef enum {
    M3_SPLIT_BUTTON_XS,
    M3_SPLIT_BUTTON_S,
    M3_SPLIT_BUTTON_M,
    M3_SPLIT_BUTTON_L,
    M3_SPLIT_BUTTON_XL
} m3_split_button_size_t;

typedef struct {
    m3_split_button_variant_t variant;
    m3_split_button_size_t size;
    const char *label;
    const void *icon;
    void (*activate)(void *user);
    void (*toggle)(void *user, bool expanded);
    void *user;
    bool disabled, expanded;
} m3_tpl_split_button_cfg_t;

typedef struct {
    lv_obj_t *face, *clip;
    m3_ripple_t ripple;
    m3_spring_t joint;
    bool pressed, hovered, focused;
} m3_split_button_side_t;

typedef struct {
    lv_obj_t *root, *content, *label, *icon, *chevron;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_split_button_cfg_t cfg;
    m3_split_button_side_t leading, trailing;
    lv_color_t fill, ink;
    uint32_t last_tick;
} m3_tpl_split_button_state_t;

lv_obj_t *m3_tpl_split_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_split_button_state_t *state,
                                     const m3_tpl_split_button_cfg_t *cfg);
void m3_tpl_split_button_sync(m3_tpl_split_button_state_t *state,
                              const m3_tpl_split_button_cfg_t *cfg);
void m3_tpl_split_button_destroy(m3_tpl_split_button_state_t *state);
void m3_tpl_split_button_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
