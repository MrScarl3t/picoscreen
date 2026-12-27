/* Purpose: Present queued Material 3 snackbars in FIFO or stable priority order.
 * Ownership: Caller owns state and context. Host owns queued text and its timer.
 * Threading: Call on the LVGL thread only.
 * Lifetime: Keep state and context alive until destroy or parent deletion.
 * Related: m3_core.h and tests/test_snackbar_host.c. */
#ifndef M3_TPL_SNACKBAR_HOST_H
#define M3_TPL_SNACKBAR_HOST_H

#include "m3_core.h"

typedef enum {
    M3_SNACKBAR_HOST_FIFO,
    M3_SNACKBAR_HOST_PRIORITY,
} m3_tpl_snackbar_host_order_t;

typedef struct {
    m3_tpl_snackbar_host_order_t order;
    size_t max_pending;
    bool queue_badge;
} m3_tpl_snackbar_host_cfg_t;

typedef struct {
    const char *message;
    const char *action_label;
    void (*action)(void *user);
    void (*dismiss)(void *user);
    void *user;
    uint32_t timeout_ms;
    int32_t priority;
    bool multiline;
    bool dismissible;
} m3_tpl_snackbar_host_item_t;

struct m3_snackbar_host_entry;

typedef struct {
    lv_obj_t *root, *message, *action, *action_label, *dismiss, *badge, *badge_label;
    lv_timer_t *timeout, *clock;
    const m3_context_t *ctx;
    m3_tpl_snackbar_host_cfg_t cfg;
    struct m3_snackbar_host_entry *active, *head, *tail;
    size_t pending;
    m3_spring_t slide;
    m3_ripple_t action_ripple, dismiss_ripple;
    uint32_t last_tick;
    bool ticking, moving;
} m3_tpl_snackbar_host_state_t;

lv_obj_t *m3_tpl_snackbar_host_create(lv_obj_t *parent, const m3_context_t *ctx,
                                      m3_tpl_snackbar_host_state_t *state,
                                      const m3_tpl_snackbar_host_cfg_t *cfg);
/* Changes waiting-item selection and future admissions. Zero max_pending is unlimited. */
void m3_tpl_snackbar_host_sync(m3_tpl_snackbar_host_state_t *state,
                               const m3_tpl_snackbar_host_cfg_t *cfg);
/* Copies text. Returns false if the host cannot accept the item. Zero timeout persists. */
bool m3_tpl_snackbar_host_enqueue(m3_tpl_snackbar_host_state_t *state,
                                  const m3_tpl_snackbar_host_item_t *item);
/* Dismisses the active item even when it has no close control. */
bool m3_tpl_snackbar_host_dismiss(m3_tpl_snackbar_host_state_t *state);
void m3_tpl_snackbar_host_destroy(m3_tpl_snackbar_host_state_t *state);
void m3_tpl_snackbar_host_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif
