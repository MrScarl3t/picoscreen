/* Purpose: Provide filled, outlined, and elevated Material 3 cards.
 * Ownership: The caller owns state, text, image sources, and callback data.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: LVGL owns the card and its children; state must outlive the card.
 * Related: m3_tpl_button and m3_core. */
#ifndef M3_TPL_CARD_H
#define M3_TPL_CARD_H

#include "m3_core.h"

typedef enum { M3_CARD_FILLED, M3_CARD_OUTLINED, M3_CARD_ELEVATED } m3_card_variant_t;

typedef struct {
    m3_card_variant_t variant;
    const char *label;
    const void *icon;
    void (*activate)(void *user);
    void *user;
    bool disabled;
} m3_tpl_card_cfg_t;

typedef struct {
    /* Add custom children to content. A nonnull activate callback makes the card interactive. */
    lv_obj_t *root, *layer, *content, *header, *icon, *label;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_card_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t effect;
    uint32_t last_tick;
    bool pressed, hover, focused, ticking;
} m3_tpl_card_state_t;

lv_obj_t *m3_tpl_card_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_card_state_t *state,
                             const m3_tpl_card_cfg_t *cfg);
void m3_tpl_card_sync(m3_tpl_card_state_t *state, const m3_tpl_card_cfg_t *cfg);
void m3_tpl_card_destroy(m3_tpl_card_state_t *state);
void m3_tpl_card_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
