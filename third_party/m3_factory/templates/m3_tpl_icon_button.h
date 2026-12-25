/* Purpose: Material 3 icon buttons with optional toggle selection.
 * Ownership: The caller owns state, context, and image sources.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: Keep state, context, and image sources alive until deletion or replacement.
 * Related: m3_core.h provides density, motion, ripple, and color roles. */
#ifndef M3_TPL_ICON_BUTTON_H
#define M3_TPL_ICON_BUTTON_H

#include "m3_core.h"

typedef enum {
    M3_ICON_BUTTON_STANDARD,
    M3_ICON_BUTTON_FILLED,
    M3_ICON_BUTTON_TONAL,
    M3_ICON_BUTTON_OUTLINED
} m3_icon_button_variant_t;

typedef enum {
    M3_ICON_BUTTON_XS,
    M3_ICON_BUTTON_S,
    M3_ICON_BUTTON_M,
    M3_ICON_BUTTON_L,
    M3_ICON_BUTTON_XL
} m3_icon_button_size_t;

typedef enum {
    M3_ICON_BUTTON_NARROW,
    M3_ICON_BUTTON_DEFAULT,
    M3_ICON_BUTTON_WIDE
} m3_icon_button_width_t;

typedef struct {
    m3_icon_button_variant_t variant;
    m3_icon_button_size_t size;
    m3_icon_button_width_t width;
    const void *icon;
    const void *selected_icon;
    void (*activate)(void *user);
    void *user;
    bool disabled, toggle, selected;
} m3_tpl_icon_button_cfg_t;

typedef struct {
    lv_obj_t *root, *face, *icon, *fallback;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_icon_button_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t corner;
    lv_color_t ink;
    uint32_t last_tick;
    float short_edge, pressed_corner, selected_corner;
    bool pressed, hover, focused, ticking;
} m3_tpl_icon_button_state_t;

lv_obj_t *m3_tpl_icon_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_icon_button_state_t *state,
                                    const m3_tpl_icon_button_cfg_t *cfg);
void m3_tpl_icon_button_sync(m3_tpl_icon_button_state_t *state,
                             const m3_tpl_icon_button_cfg_t *cfg);
void m3_tpl_icon_button_destroy(m3_tpl_icon_button_state_t *state);
void m3_tpl_icon_button_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
