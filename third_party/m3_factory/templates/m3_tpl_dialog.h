/* Purpose: Material 3 basic and custom dialogs.
 * Ownership: Caller owns state and context. LVGL owns the view hierarchy.
 * Threading: Create, sync, callbacks, and teardown run on the LVGL thread.
 * Lifetime: Keep state, context, callback data, and input groups alive through teardown.
 * Related: m3_core.h provides theme, sizing, type, motion, and interaction helpers. */
#ifndef M3_TPL_DIALOG_H
#define M3_TPL_DIALOG_H

#include "m3_core.h"
#include <stddef.h>

typedef struct {
    const char *label;
    void (*activate)(void *user);
    void *user;
    bool dismiss;
} m3_dialog_action_t;

typedef struct {
    const char *headline;
    const char *body;
    const void *icon;
    void (*build_content)(lv_obj_t *parent, void *user);
    void *content_user;
    const m3_dialog_action_t *actions;
    size_t action_count;
    void (*dismiss)(void *user);
    void *user;
    lv_obj_t *opener;
    float width_dp;
    bool open;
    bool modal;
    bool dismiss_on_outside;
    bool dismiss_on_back;
} m3_tpl_dialog_cfg_t;

typedef struct m3_dialog_input m3_dialog_input_t;

typedef struct {
    lv_obj_t *root, *owner, *panel, *icon, *headline, *body, *custom, *actions;
    lv_obj_t *opener;
    lv_group_t *group;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_dialog_cfg_t cfg;
    m3_dialog_input_t *inputs;
    m3_spring_t motion;
    uint32_t last_tick;
    int32_t actions_width;
    bool visible, expanded, dismissed;
} m3_tpl_dialog_state_t;

/* A caller-driven false-to-true open transition rearms dismissal. */
lv_obj_t *m3_tpl_dialog_create(lv_obj_t *parent, const m3_context_t *ctx,
                               m3_tpl_dialog_state_t *state, const m3_tpl_dialog_cfg_t *cfg);
void m3_tpl_dialog_sync(m3_tpl_dialog_state_t *state, const m3_tpl_dialog_cfg_t *cfg);
void m3_tpl_dialog_destroy(m3_tpl_dialog_state_t *state);
void m3_tpl_dialog_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
