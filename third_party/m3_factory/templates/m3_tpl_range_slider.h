/* Purpose: Material 3 range slider with two normalized endpoints.
 * Ownership: The caller owns the state and lends the context and callback data.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the slider root is deleted.
 * Related: m3_core.h provides theme, density and interaction helpers. */
#ifndef M3_TPL_RANGE_SLIDER_H
#define M3_TPL_RANGE_SLIDER_H

#include "m3_core.h"

typedef struct {
    float lower, upper;
    uint16_t steps; /* Equal intervals over [0, 1]. Zero is continuous. */
    void (*change)(float lower, float upper, void *user);
    void *user;
    bool disabled, rtl;
} m3_tpl_range_slider_cfg_t;

typedef struct {
    lv_obj_t *root, *handle[2], *label, *ripple_clip;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_range_slider_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t press_width[2];
    float shown[2], slide_from, press_fraction, drag_offset;
    uint32_t slide_started, last_tick;
    int32_t press_x;
    int active_thumb, focus_thumb, slide_thumb, label_value;
    bool pressed, dragging, focused, ticking;
} m3_tpl_range_slider_state_t;

lv_obj_t *m3_tpl_range_slider_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_range_slider_state_t *state,
                                     const m3_tpl_range_slider_cfg_t *cfg);
void m3_tpl_range_slider_sync(m3_tpl_range_slider_state_t *state,
                              const m3_tpl_range_slider_cfg_t *cfg);
void m3_tpl_range_slider_destroy(m3_tpl_range_slider_state_t *state);
void m3_tpl_range_slider_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
