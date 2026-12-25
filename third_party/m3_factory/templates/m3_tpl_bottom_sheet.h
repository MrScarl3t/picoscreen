/*
 * Purpose: Compose a standard or modal Material 3 bottom sheet.
 * Ownership: Caller owns state and may add children to its content object.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_core.h.
 */
#ifndef M3_TPL_BOTTOM_SHEET_H
#define M3_TPL_BOTTOM_SHEET_H

#include "m3_core.h"

typedef enum { M3_BOTTOM_SHEET_STANDARD, M3_BOTTOM_SHEET_MODAL } m3_bottom_sheet_variant_t;
typedef enum {
    M3_BOTTOM_SHEET_HIDDEN,
    M3_BOTTOM_SHEET_PARTIAL,
    M3_BOTTOM_SHEET_EXPANDED
} m3_bottom_sheet_anchor_t;

typedef struct {
    int32_t hidden, partial, expanded;
    bool has_partial;
} m3_bottom_sheet_anchors_t;

typedef struct {
    m3_bottom_sheet_variant_t variant;
    m3_bottom_sheet_anchor_t anchor;
    float height_dp;
} m3_tpl_bottom_sheet_cfg_t;

typedef struct {
    lv_obj_t *root, *scrim, *sheet, *content, *handle, *grip;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_bottom_sheet_cfg_t cfg;
    m3_bottom_sheet_anchors_t anchors;
    m3_spring_t slide, fade;
    m3_ripple_t ripple;
    int32_t width, height, handle_height;
    int32_t start_y, last_y;
    float start_position, drag_velocity;
    uint32_t last_tick, last_sample;
    bool dragging;
} m3_tpl_bottom_sheet_state_t;

/* Lengths and positions are in pixels, measured from the top of the viewport.
 * When has_partial is false, partial resolves to expanded.
 */
m3_bottom_sheet_anchors_t m3_bottom_sheet_anchors(int32_t viewport, int32_t sheet_height);
float m3_bottom_sheet_clamp(m3_bottom_sheet_anchors_t anchors, float position);
/* Velocity is in pixels per second and is positive toward the hidden anchor. */
m3_bottom_sheet_anchor_t m3_bottom_sheet_settle(m3_bottom_sheet_anchors_t anchors,
                                                m3_density_t density, float position,
                                                float velocity);

lv_obj_t *m3_tpl_bottom_sheet_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_bottom_sheet_state_t *state,
                                     const m3_tpl_bottom_sheet_cfg_t *cfg);
void m3_tpl_bottom_sheet_sync(m3_tpl_bottom_sheet_state_t *state,
                              const m3_tpl_bottom_sheet_cfg_t *cfg);
void m3_tpl_bottom_sheet_destroy(m3_tpl_bottom_sheet_state_t *state);
void m3_tpl_bottom_sheet_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
