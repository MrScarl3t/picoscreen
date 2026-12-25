/* Purpose: Present a Material 3 message with optional action and dismissal.
 * Ownership: The caller owns state and context. LVGL owns the object tree.
 * Threading: Call on the LVGL thread.
 * Lifetime: Keep state and context alive until destroy or parent deletion.
 * Related: m3_core.h provides roles, density, typography, and interaction. */
#ifndef M3_TPL_SNACKBAR_H
#define M3_TPL_SNACKBAR_H

#include "m3_core.h"

typedef struct {
    const char *message;
    const char *action_label;
    void (*action)(void *user);
    void (*dismiss)(void *user);
    void *user;
    uint32_t timeout_ms;
    bool multiline;
    bool dismissible;
    bool docked;
} m3_tpl_snackbar_cfg_t;

typedef struct {
    lv_obj_t *root, *row, *message, *action, *action_label, *dismiss, *icon;
    lv_timer_t *clock, *timeout;
    const m3_context_t *ctx;
    m3_tpl_snackbar_cfg_t cfg;
    m3_ripple_t action_ripple, dismiss_ripple;
    m3_spring_t slide;
    uint32_t last_tick;
    bool moving, ticking, finished;
} m3_tpl_snackbar_state_t;

/* A zero timeout stays open until a control is activated. Expiry calls dismiss. */
lv_obj_t *m3_tpl_snackbar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_snackbar_state_t *state, const m3_tpl_snackbar_cfg_t *cfg);
/* Copies the text. A sync after completion presents the snackbar again. */
void m3_tpl_snackbar_sync(m3_tpl_snackbar_state_t *state, const m3_tpl_snackbar_cfg_t *cfg);
void m3_tpl_snackbar_destroy(m3_tpl_snackbar_state_t *state);
void m3_tpl_snackbar_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
