/*
 * Purpose: Hold-to-confirm default reset bindings for settings buttons and segments.
 * Ownership: Callers own widgets; module owns a bounded binding table and one modal.
 * Thread/reentrancy: Single UI thread only; hold callbacks run from LVGL events.
 * Allocation/lifetime: No heap; bindings clear on button delete; modal self-deletes.
 * Related: ui/ps_ui.h, ui/ps_ui_intent.h, ui/widgets/ps_ui_button.h, ui/widgets/ps_ui_modal.h.
 */
#ifndef PS_MODAL_RESET_H
#define PS_MODAL_RESET_H

#include "lvgl.h"

/* Attaches hold-to-confirm reset to one settings button (keeps its user_data). */
void ps_modal_reset_attach(lv_obj_t *button, const char *setting_name, const char *key,
                           lv_event_cb_t on_applied);
/* Attaches hold-to-confirm reset to every chip button in a segmented control. */
void ps_modal_reset_attach_segment(lv_obj_t *segment, const char *setting_name, const char *key,
                                   lv_event_cb_t on_applied);

#endif /* PS_MODAL_RESET_H */
