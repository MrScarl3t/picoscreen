/* Purpose: Material 3 Expressive toggle button.
 * Ownership: Caller owns state and context; labels and icon sources are borrowed.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_core.h.
 */
#ifndef M3_TPL_TOGGLE_BUTTON_H
#define M3_TPL_TOGGLE_BUTTON_H

#include "m3_core.h"

typedef enum {
    M3_TOGGLE_BUTTON_FILLED,
    M3_TOGGLE_BUTTON_TONAL,
    M3_TOGGLE_BUTTON_OUTLINED,
    M3_TOGGLE_BUTTON_ELEVATED,
    M3_TOGGLE_BUTTON_TEXT
} m3_toggle_button_variant_t;

typedef enum {
    M3_TOGGLE_BUTTON_XS,
    M3_TOGGLE_BUTTON_S,
    M3_TOGGLE_BUTTON_M,
    M3_TOGGLE_BUTTON_L,
    M3_TOGGLE_BUTTON_XL
} m3_toggle_button_size_t;

typedef struct {
    m3_toggle_button_variant_t variant;
    m3_toggle_button_size_t size;
    const char *label;
    const void *icon;
    void (*change)(bool checked, void *user);
    void *user;
    bool square, checked, disabled;
} m3_tpl_toggle_button_cfg_t;

typedef struct {
    lv_obj_t *root, *face, *row, *icon, *label;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_toggle_button_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t corner;
    lv_color_t ink;
    uint32_t last_tick;
    bool pressed, hover, focused, running;
} m3_tpl_toggle_button_state_t;

lv_obj_t *m3_tpl_toggle_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                      m3_tpl_toggle_button_state_t *state,
                                      const m3_tpl_toggle_button_cfg_t *cfg);
void m3_tpl_toggle_button_sync(m3_tpl_toggle_button_state_t *state,
                               const m3_tpl_toggle_button_cfg_t *cfg);
void m3_tpl_toggle_button_destroy(m3_tpl_toggle_button_state_t *state);
void m3_tpl_toggle_button_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
