/* Purpose: Publish semantic label, role and state to an optional accessibility callback.
 * Ownership: Caller owns the hook, callback context, object and label.
 * Threading: Publish on the LVGL display thread.
 * Lifetime: The callback borrows the object and label for the call.
 * Related: m3_a11y_hooks.c and docs/a11y_hooks.md.
 */
#ifndef M3_A11Y_HOOKS_H
#define M3_A11Y_HOOKS_H

#include <lvgl/lvgl.h>
#include <stdint.h>

typedef enum {
    M3_A11Y_ROLE_NONE,
    M3_A11Y_ROLE_BUTTON,
    M3_A11Y_ROLE_CHECKBOX,
    M3_A11Y_ROLE_SWITCH,
    M3_A11Y_ROLE_SLIDER,
    M3_A11Y_ROLE_TEXT
} m3_a11y_role_t;

enum {
    M3_A11Y_STATE_NONE = 0,
    M3_A11Y_STATE_DISABLED = 1u << 0,
    M3_A11Y_STATE_FOCUSED = 1u << 1,
    M3_A11Y_STATE_CHECKED = 1u << 2,
    M3_A11Y_STATE_SELECTED = 1u << 3,
    M3_A11Y_STATE_EXPANDED = 1u << 4
};

typedef void (*m3_a11y_callback_t)(void *user, const lv_obj_t *object, const char *label,
                                   m3_a11y_role_t role, uint32_t state);

typedef struct {
    m3_a11y_callback_t callback;
    void *user;
} m3_a11y_hooks_t;

/* A NULL hook or callback disables publication. A NULL label denotes no label. */
void m3_a11y_publish(const m3_a11y_hooks_t *hooks, const lv_obj_t *object, const char *label,
                     m3_a11y_role_t role, uint32_t state);

#endif
