/*
 * Purpose: Material 3 Expressive buttons, groups, split and hold buttons.
 * Ownership: LVGL parent owns widgets; caller owns callbacks.
 * Threading: Single UI thread; no shared mutable state beyond static styles.
 * Lifetime: LVGL objects; hold-button state is freed on deletion.
 * Related: m3e_tokens, m3e_motion.
 */
#ifndef M3E_BUTTON_H
#define M3E_BUTTON_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    M3E_BUTTON_FILLED = 0,
    M3E_BUTTON_TONAL,
    M3E_BUTTON_OUTLINED,
    M3E_BUTTON_TEXT,
    M3E_BUTTON_DANGER,
    M3E_BUTTON_ESTOP,
    M3E_BUTTON_STANDARD, /* neutral surface-high button with a hairline */
    M3E_BUTTON_PILL      /* filled primary with a full pill radius */
} m3e_button_variant_t;

lv_obj_t *m3e_button_create(lv_obj_t *parent, const char *label, m3e_button_variant_t variant);
void m3e_button_set_label(lv_obj_t *button, const char *label);
void m3e_button_set_checked(lv_obj_t *button, bool checked);
bool m3e_button_get_checked(const lv_obj_t *button);

lv_obj_t *m3e_button_group_create(lv_obj_t *parent);
void m3e_button_group_add(lv_obj_t *group, lv_obj_t *button);

lv_obj_t *m3e_split_button_create(lv_obj_t *parent, const char *label, const char *menu_label);

lv_obj_t *m3e_hold_button_create(lv_obj_t *parent, const char *label, lv_event_cb_t on_complete);
void m3e_hold_button_set_cb(lv_obj_t *button, lv_event_cb_t on_complete);

typedef struct {
    const char *icon;
    lv_event_cb_t clicked;
    void *user_data;
    bool emphasized;
    bool disabled;
} m3e_toolbar_action_t;

/* The action descriptors are consumed at construction. Callback user data is borrowed. */
lv_obj_t *m3e_floating_toolbar_create(lv_obj_t *parent, const m3e_toolbar_action_t *actions,
                                      uint32_t count, const m3e_toolbar_action_t *fab);

#ifdef __cplusplus
}
#endif

#endif /* M3E_BUTTON_H */
