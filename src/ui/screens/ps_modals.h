/*
 * Purpose: Declares the modal set: temperature, preheat, light, fans, alerts, offline E-STOP,
 * file actions.
 * Ownership: Modals create their own LVGL subtree under the given layer.
 * Threading: Single UI thread; all callbacks fire in the LVGL loop.
 * Lifetime: Modal objects self-delete on close; action state is freed with the dialog.
 * Related: ui/screens/ps_modals.c, ps_modal_print.c, ps_modal_usb.c, libs/m3e/ps_ui_m3_modal.h
 */
#ifndef PS_MODALS_H
#define PS_MODALS_H

#include "core/ps_intent.h"
#include "ui/ps_ui.h"
#include "ui/widgets/ps_ui_widgets.h"

/* Shared modal chrome: 92% width (280..440 px), compact padding, and a
   scrollable body when content exceeds the layer height. Footer buttons are
   uniform height so every dialog shares one action row. */
lv_obj_t *ps_modal_open(lv_obj_t *parent, const char *title);
void ps_modal_finish(lv_obj_t *dialog);
lv_obj_t *ps_modal_footer_button(lv_obj_t *dialog, const char *label,
                                 ps_ui_m3_button_variant_t variant);

/* Shared action-row helpers for the motion/preheat/light/fans dialogs. */
int32_t ps_modal_action_height(void);
lv_obj_t *ps_modal_action_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb,
                                 uintptr_t code, ps_ui_m3_button_variant_t variant);
lv_obj_t *ps_modal_slider_block(lv_obj_t *parent, const char *name, int32_t min, int32_t max,
                                int32_t value, const char *suffix, lv_obj_t **out_label);
void ps_modal_slider_label_cb(lv_event_t *e);

void ps_modal_temp(lv_obj_t *parent, const ps_ui_ctx *ctx, const char *title,
                   ps_heater_target heater, int initial);
void ps_modal_motion(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_preheat(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_light(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_fans(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_alerts(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_power(lv_obj_t *parent, const ps_ui_ctx *ctx);
/* High-contrast notice when E-STOP is pressed while Moonraker is offline. */
void ps_modal_estop_offline(lv_obj_t *parent);
/* Unified internal file action popup for the given name/path. */
void ps_modal_print(lv_obj_t *parent, const char *filename);
/* Tailored USB file action popup: Print, Copy to Internal, Cancel. */
void ps_modal_usb_file(lv_obj_t *parent, const char *path, const char *display_name);
void ps_toast(lv_obj_t *parent, const char *text);

#endif /* PS_MODALS_H */
