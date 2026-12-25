/* Purpose: Material 3 assist, filter, input and suggestion chips.
 * Ownership: The caller owns the state, context and image sources.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Destroy explicitly or let the parent delete the chip.
 * Related: m3_core.h provides the roles, typography and motion tokens. */
#ifndef M3_TPL_CHIP_H
#define M3_TPL_CHIP_H

#include "m3_core.h"

typedef enum {
    M3_CHIP_ASSIST,
    M3_CHIP_FILTER,
    M3_CHIP_INPUT,
    M3_CHIP_SUGGESTION
} m3_chip_variant_t;

typedef struct {
    m3_chip_variant_t variant;
    const char *label;
    const void *icon;
    void (*activate)(void *user);
    void (*remove)(void *user);
    void *user;
    /* A filter click updates the state's selected value before notifying activate. */
    bool elevated, selected, removable, disabled;
} m3_tpl_chip_cfg_t;

typedef struct {
    lv_obj_t *root, *face, *action, *icon, *label, *remove_target, *remove_icon;
    lv_obj_t *pressed, *hovered, *focused;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_chip_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t selection, effects;
    lv_color_t ink;
    uint32_t last_tick;
    bool running;
} m3_tpl_chip_state_t;

lv_obj_t *m3_tpl_chip_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_chip_state_t *state,
                             const m3_tpl_chip_cfg_t *cfg);
void m3_tpl_chip_sync(m3_tpl_chip_state_t *state, const m3_tpl_chip_cfg_t *cfg);
void m3_tpl_chip_destroy(m3_tpl_chip_state_t *state);
void m3_tpl_chip_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
