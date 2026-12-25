/* Purpose: Material 3 Expressive button with a separate touch target and visual face.
 * Ownership: Caller owns state and context. LVGL owns the object tree.
 * Threading: Create, sync and destroy on the LVGL thread only.
 * Lifetime: Keep state and context alive until the root is deleted. Config is copied.
 * Related: m3_core.h, tests/test_button.c and gallery/main.c.
 */
#ifndef M3_TPL_BUTTON_H
#define M3_TPL_BUTTON_H
#include "m3_core.h"

typedef enum {
    M3_BUTTON_FILLED,
    M3_BUTTON_TONAL,
    M3_BUTTON_OUTLINED,
    M3_BUTTON_ELEVATED,
    M3_BUTTON_TEXT
} m3_button_variant_t;
typedef enum { M3_BUTTON_XS, M3_BUTTON_S, M3_BUTTON_M, M3_BUTTON_L, M3_BUTTON_XL } m3_button_size_t;
typedef struct {
    m3_button_variant_t variant;
    m3_button_size_t size;
    const char *label;
    const void *icon;
    void (*activate)(void *user);
    void *user;
    bool disabled, loading;
} m3_tpl_button_cfg_t;

typedef struct {
    lv_obj_t *root, *face, *row, *slot, *icon, *label;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_button_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t corner;
    lv_color_t ink;
    uint32_t last_tick, phase;
    bool pressed, hover, focused;
} m3_tpl_button_state_t;

/* Zero-init state. Label is copied by LVGL. Image source and callback data are borrowed. */
lv_obj_t *m3_tpl_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                               m3_tpl_button_state_t *state, const m3_tpl_button_cfg_t *cfg);
void m3_tpl_button_sync(m3_tpl_button_state_t *state, const m3_tpl_button_cfg_t *cfg);
void m3_tpl_button_destroy(m3_tpl_button_state_t *state);
void m3_tpl_button_demo(lv_obj_t *stage, const m3_context_t *ctx);
#endif
