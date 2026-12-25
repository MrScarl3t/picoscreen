// Purpose: Material 3 floating action button with icon and extended layouts.
// Ownership: The caller owns state and context. LVGL owns the object tree.
// Threading: Create, sync and destroy on the LVGL thread.
// Lifetime: Keep state, context and image sources alive while in use. Sync copies label text.
// Related: m3_tpl_button and m3_core.
#ifndef M3_TPL_FAB_H
#define M3_TPL_FAB_H

#include "m3_core.h"

typedef enum { M3_FAB_SMALL, M3_FAB_STANDARD, M3_FAB_MEDIUM, M3_FAB_LARGE } m3_fab_size_t;
typedef enum { M3_FAB_PRIMARY, M3_FAB_SECONDARY, M3_FAB_TERTIARY } m3_fab_variant_t;

typedef struct {
    m3_fab_variant_t variant;
    m3_fab_size_t size;
    const char *label;
    const void *icon;
    void (*activate)(void *user);
    void *user;
    bool extended, disabled;
} m3_tpl_fab_cfg_t;

typedef struct {
    lv_obj_t *root, *face, *wash, *slot, *icon, *label;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_fab_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t expansion, label_opacity, wash_opacity;
    lv_color_t ink;
    int32_t height, icon_size, leading, trailing, gap, expanded_width, envelope_width;
    uint32_t last_tick;
    bool pressed, hover, focused, ticking;
} m3_tpl_fab_state_t;

lv_obj_t *m3_tpl_fab_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_fab_state_t *state,
                            const m3_tpl_fab_cfg_t *cfg);
void m3_tpl_fab_sync(m3_tpl_fab_state_t *state, const m3_tpl_fab_cfg_t *cfg);
void m3_tpl_fab_destroy(m3_tpl_fab_state_t *state);
void m3_tpl_fab_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
