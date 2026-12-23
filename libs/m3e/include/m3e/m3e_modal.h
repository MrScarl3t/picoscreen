/*
 * Purpose: modal dialogs, confirm dialog, toast and the split temperature keypad dialog.
 * Ownership: each dialog owns its scrim and children; callbacks are caller-owned.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: callback state freed with the dialog; toast self-deletes.
 * Related: m3e_tokens, m3e_button, m3e_inputs.
 */
#ifndef M3E_MODAL_H
#define M3E_MODAL_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*m3e_confirm_cb_t)(void *user_data);
typedef void (*m3e_temp_apply_cb_t)(float value, void *user_data);

lv_obj_t *m3e_modal_create(lv_obj_t *parent, const char *title);
/* Set an explicit dialog width, including its maximum-width constraint. */
void m3e_modal_set_width(lv_obj_t *dialog, int32_t width);
void m3e_modal_set_title(lv_obj_t *dialog, const char *title);
/* Force compact (18 px radius, 12 px padding, 28x28 close) or desktop metrics. */
void m3e_modal_set_compact(lv_obj_t *dialog, bool compact);
lv_obj_t *m3e_modal_body(lv_obj_t *dialog);
lv_obj_t *m3e_modal_footer(lv_obj_t *dialog);
void m3e_modal_close(lv_obj_t *dialog);

lv_obj_t *m3e_confirm_dialog(lv_obj_t *parent, const char *title, const char *message,
                             const char *confirm_label, const char *cancel_label,
                             m3e_confirm_cb_t on_confirm, void *user_data);

/* Takes ownership of user_data; release runs once after confirm, cancel, or deletion. */
lv_obj_t *m3e_confirm_dialog_owned(lv_obj_t *parent, const char *title, const char *message,
                                   const char *confirm_label, const char *cancel_label,
                                   m3e_confirm_cb_t on_confirm, void *user_data,
                                   m3e_confirm_cb_t release);

/* Zero duration waits for action or deletion. A NULL label omits the action.
 * The action callback runs after dismissal. */
lv_obj_t *m3e_snackbar_create(lv_obj_t *parent, const char *text, uint32_t duration_ms,
                              const char *action_label, m3e_confirm_cb_t action, void *user_data);
lv_obj_t *m3e_toast_create(lv_obj_t *parent, const char *text, uint32_t duration_ms);

lv_obj_t *m3e_temp_dialog_create(lv_obj_t *parent, const char *title, float initial,
                                 m3e_temp_apply_cb_t on_apply, void *user_data);
void m3e_temp_dialog_set_value(lv_obj_t *dialog, float value);
float m3e_temp_dialog_get_value(const lv_obj_t *dialog);
void m3e_temp_dialog_close(lv_obj_t *dialog);

#ifdef __cplusplus
}
#endif

#endif /* M3E_MODAL_H */
