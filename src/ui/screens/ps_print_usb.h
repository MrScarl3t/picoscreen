/*
 * Purpose: Declares the USB drive tab body builder for the Print screen.
 * Ownership: Creates widgets under the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; borrows file entries from the UI model.
 * Related: ui/screens/ps_print.c, ui/ps_ui_util.h, ui/screens/ps_modals.h
 */
#ifndef PS_PRINT_USB_H
#define PS_PRINT_USB_H

#include "ui/ps_ui.h"

lv_obj_t *ps_print_usb_page(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_PRINT_USB_H */
