/*
 * Purpose: Declares the eco modal set: temperature, preheat, light, fans, alerts, power.
 * Ownership: Modals create their own LVGL subtree under the given layer.
 * Threading: Single UI thread; all callbacks fire in the LVGL loop.
 * Lifetime: Modal objects self-delete on close; callbacks carry no heap state.
 * Related: ui/screens/ps_modals.c, libs/m3e/m3e_modal.h
 */
#ifndef PS_MODALS_H
#define PS_MODALS_H

#include "ui/ps_ui.h"

void ps_modal_temp(lv_obj_t *parent, const ps_ui_ctx *ctx, const char *title, int initial);
void ps_modal_motion(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_preheat(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_light(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_fans(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_alerts(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_power(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_confirm(lv_obj_t *parent, const char *title, const char *message, const char *action);
void ps_modal_print(lv_obj_t *parent, const char *filename);
void ps_toast(lv_obj_t *parent, const char *text);

#endif /* PS_MODALS_H */
