/*
 * Purpose: modal scrim/dialog containers and confirm dialogs for first-party UI.
 * Ownership: each dialog owns its scrim and children; callbacks are caller-owned.
 * Thread/reentrancy: single UI thread only; callbacks are not reentrant.
 * Allocation/lifetime: confirm state freed on dialog delete; release runs once.
 * Related: ui/ps_ui_m3.h, ui/widgets/ps_temp_dialog.h
 */
#ifndef PS_UI_MODAL_H
#define PS_UI_MODAL_H

#include <stdbool.h>
#include <stdint.h>

#include "ui/ps_ui_m3.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ps_ui_m3_confirm_cb_t)(void *user_data);

/* Creates a centered modal dialog under parent; title may be NULL. */
lv_obj_t *ps_ui_m3_modal_create(lv_obj_t *parent, const char *title);
/* Creates a centered modal with a caller-supplied close button label. */
lv_obj_t *ps_ui_m3_modal_create_with_close_label(lv_obj_t *parent, const char *title,
                                                 const char *close_label);
/* Sets an explicit dialog width, including its maximum-width constraint. */
void ps_ui_m3_modal_set_width(lv_obj_t *dialog, int32_t width);
/* Updates the header title label; NULL clears the text. */
void ps_ui_m3_modal_set_title(lv_obj_t *dialog, const char *title);
/* Forces compact metrics (18 px radius, 12 px padding, 32 px close) or desktop. */
void ps_ui_m3_modal_set_compact(lv_obj_t *dialog, bool compact);
/* Returns the dialog content body container, or NULL when dialog is NULL. */
lv_obj_t *ps_ui_m3_modal_body(lv_obj_t *dialog);
/* Returns the dialog footer action row, or NULL when dialog is NULL. */
lv_obj_t *ps_ui_m3_modal_footer(lv_obj_t *dialog);
/* Deletes the scrim and the entire modal tree. */
void ps_ui_m3_modal_close(lv_obj_t *dialog);

/* Creates a confirm dialog; user_data is borrowed. */
lv_obj_t *ps_ui_m3_confirm_dialog(lv_obj_t *parent, const char *title, const char *message,
                                  const char *confirm_label, const char *cancel_label,
                                  ps_ui_m3_confirm_cb_t on_confirm, void *user_data);

/* Takes ownership of user_data; release runs once after confirm, cancel, or deletion. */
lv_obj_t *ps_ui_m3_confirm_dialog_owned(lv_obj_t *parent, const char *title, const char *message,
                                        const char *confirm_label, const char *cancel_label,
                                        ps_ui_m3_confirm_cb_t on_confirm, void *user_data,
                                        ps_ui_m3_confirm_cb_t release);

#ifdef __cplusplus
}
#endif

#endif /* PS_UI_MODAL_H */
