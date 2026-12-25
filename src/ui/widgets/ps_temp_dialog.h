/*
 * Purpose: split temperature dialog with readout, hold steppers, presets, and integer keypad.
 * Ownership: returned dialog and its scrim belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only; dialog state and callbacks are not reentrant.
 * Allocation/lifetime: one state block per dialog, freed on delete; apply fires after dismissal.
 * Related: ui/ps_ui_m3.h, ui/screens, CMakeLists.txt
 */
#ifndef PS_TEMP_DIALOG_H
#define PS_TEMP_DIALOG_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ps_temp_apply_cb_t)(float value, void *user_data);

/* Creates a centered modal dialog under parent; initial clamps to 0..300 whole degrees. */
lv_obj_t *ps_temp_dialog_create(lv_obj_t *parent, const char *title, float initial,
                                ps_temp_apply_cb_t on_apply, void *user_data);
/* Rounds to whole degrees, clamps to 0..300, and marks the target as saved. */
void ps_temp_dialog_set_value(lv_obj_t *dialog, float value);
/* Returns the current whole-degree value, or 0 when dialog is NULL or invalid. */
float ps_temp_dialog_get_value(lv_obj_t *dialog);
/* Dismisses the dialog by deleting its scrim parent; safe for NULL. */
void ps_temp_dialog_close(lv_obj_t *dialog);

#ifdef __cplusplus
}
#endif

#endif /* PS_TEMP_DIALOG_H */
