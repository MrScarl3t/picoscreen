/*
 * Purpose: Material 3 buttons, connected/filter bars, hold, split, and toolbar widgets.
 * Ownership: LVGL parent tree owns widgets; caller owns callbacks and toolbar descriptors.
 * Threading: Single UI thread; widget factories and setters are not reentrant.
 * Allocation/lifetime: LVGL objects; hold state is allocated at create and freed on delete.
 * Related: ui/ps_ui_m3.h, ui/widgets/ps_ui_button.c
 */
#ifndef PS_UI_BUTTON_H
#define PS_UI_BUTTON_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "ui/ps_ui_m3.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PS_UI_M3_BUTTON_FILLED = 0,
    PS_UI_M3_BUTTON_TONAL,
    PS_UI_M3_BUTTON_OUTLINED,
    PS_UI_M3_BUTTON_TEXT,
    PS_UI_M3_BUTTON_DANGER,
    PS_UI_M3_BUTTON_ESTOP,
    PS_UI_M3_BUTTON_STANDARD, /* neutral surface-high button with a hairline */
    PS_UI_M3_BUTTON_PILL      /* filled primary with a full pill radius */
} ps_ui_m3_button_variant_t;

lv_obj_t *ps_ui_m3_button_create(lv_obj_t *parent, const char *label,
                                 ps_ui_m3_button_variant_t variant);
void ps_ui_m3_button_set_label(lv_obj_t *button, const char *label);
lv_obj_t *ps_ui_m3_button_face(lv_obj_t *button);
void ps_ui_m3_button_set_checked(lv_obj_t *button, bool checked);
bool ps_ui_m3_button_get_checked(const lv_obj_t *button);
lv_obj_t *ps_ui_m3_icon_button_create(lv_obj_t *parent, m3_material_symbol_t symbol,
                                      ps_ui_m3_button_variant_t variant);
lv_obj_t *ps_ui_m3_toggle_button_create(lv_obj_t *parent, const char *label, bool checked);
/* Extend a button vertically and reserve the required space in its flex row. */
void ps_ui_m3_button_extend_in_row(lv_obj_t *button, int32_t outset);

lv_obj_t *ps_ui_m3_button_group_create(lv_obj_t *parent);
void ps_ui_m3_button_group_add(lv_obj_t *group, lv_obj_t *button);

lv_obj_t *ps_ui_m3_split_button_create(lv_obj_t *parent, const char *label, const char *menu_label);

lv_obj_t *ps_ui_m3_hold_button_create(lv_obj_t *parent, const char *label,
                                      lv_event_cb_t on_complete);
void ps_ui_m3_hold_button_set_cb(lv_obj_t *button, lv_event_cb_t on_complete);

typedef struct {
    const char *icon;
    lv_event_cb_t clicked;
    void *user_data;
    bool emphasized;
    bool disabled;
} ps_ui_m3_toolbar_action_t;

/* The action descriptors are consumed at construction. Callback user data is borrowed. */
lv_obj_t *ps_ui_m3_floating_toolbar_create(lv_obj_t *parent,
                                           const ps_ui_m3_toolbar_action_t *actions, uint32_t count,
                                           const ps_ui_m3_toolbar_action_t *fab);

lv_obj_t *ps_ui_m3_connected_group_create(lv_obj_t *parent);
lv_obj_t *ps_ui_m3_connected_group_add(lv_obj_t *bar, const char *label, bool selected,
                                       lv_event_cb_t clicked, void *user_data);
void ps_ui_m3_connected_group_select(lv_obj_t *bar, uint32_t active, bool animate);

lv_obj_t *ps_ui_m3_filter_bar_create(lv_obj_t *parent);
lv_obj_t *ps_ui_m3_filter_bar_add(lv_obj_t *bar, const char *label, bool checked,
                                  lv_event_cb_t changed, void *user_data);

#ifdef __cplusplus
}
#endif

#endif /* PS_UI_BUTTON_H */
