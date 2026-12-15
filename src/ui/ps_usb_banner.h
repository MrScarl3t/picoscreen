/*
 * Purpose: Declares the hot-plug USB banner rendered in the shell content slot.
 * Ownership: Module owns static root/timer state; LVGL owns the banner subtree.
 * Threading: Single UI thread only; update/reset/attach run on model or rebuild.
 * Lifetime: Banner and timer self-delete with the shell; delete clears timer/root.
 * Related: ui/ps_ui.c, ui/ps_shell.c, ui/screens/ps_print.c, ui/ps_ui_util.h
 */
#ifndef PS_USB_BANNER_H
#define PS_USB_BANNER_H

#include <stdbool.h>

/* Shows the hot-plug banner once per insertion; false hides and resets state. */
void ps_usb_banner_update(bool present);
/* Recreates the banner in the current shell slot after a shell rebuild. */
void ps_usb_banner_attach(void);
/* Deletes any visible banner/timer and clears insertion memory. */
void ps_usb_banner_reset(void);

#endif /* PS_USB_BANNER_H */
