/* Purpose: Compose selectable Material 3 button groups.
 * Ownership: Caller owns state and keeps the context and label strings valid.
 * Threading: Create, sync and destroy on the LVGL thread.
 * Lifetime: Deleting the parent releases the group timer and all child objects.
 * Related: m3_core.h, m3_tpl_button.h. */
#ifndef M3_TPL_BUTTON_GROUP_H
#define M3_TPL_BUTTON_GROUP_H

#include "m3_core.h"

enum { M3_BUTTON_GROUP_MAX_SEGMENTS = 8 };

typedef enum { M3_BUTTON_GROUP_CONNECTED, M3_BUTTON_GROUP_SPACED } m3_button_group_variant_t;

typedef struct {
    const char *label;
    uint16_t weight;
    bool disabled;
} m3_button_group_segment_cfg_t;

typedef struct {
    m3_button_group_variant_t variant;
    /* Width is in dp and expands if needed to fit the minimum touch targets. */
    uint16_t width_dp;
    unsigned count;
    m3_button_group_segment_cfg_t segments[M3_BUTTON_GROUP_MAX_SEGMENTS];
    uint32_t selected_mask;
    bool weighted, multi_select;
    void (*changed)(uint32_t selected_mask, void *user);
    void *user;
} m3_tpl_button_group_cfg_t;

struct m3_tpl_button_group_state;

typedef struct {
    struct m3_tpl_button_group_state *group;
    lv_obj_t *touch, *face, *clip, *label;
    m3_ripple_t ripple;
    m3_spring_t selection;
    lv_color_t fill, ink;
    int32_t left_radius, right_radius;
    unsigned index;
    bool visible, pressed, hovered, focused;
} m3_button_group_segment_state_t;

typedef struct m3_tpl_button_group_state {
    lv_obj_t *root;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_button_group_cfg_t cfg;
    m3_button_group_segment_state_t segments[M3_BUTTON_GROUP_MAX_SEGMENTS];
    uint32_t last_tick;
    bool clock_running;
} m3_tpl_button_group_state_t;

lv_obj_t *m3_tpl_button_group_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_button_group_state_t *state,
                                     const m3_tpl_button_group_cfg_t *cfg);
void m3_tpl_button_group_sync(m3_tpl_button_group_state_t *state,
                              const m3_tpl_button_group_cfg_t *cfg);
void m3_tpl_button_group_destroy(m3_tpl_button_group_state_t *state);
void m3_tpl_button_group_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
