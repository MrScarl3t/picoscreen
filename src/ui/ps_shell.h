/*
 * Purpose: Builds adaptive chrome: nav rail/bar, E-STOP, banner slots, USB strip slot.
 * Ownership: Module owns chrome objects under the caller's screen.
 * Threading: Single UI thread; callbacks fire in the LVGL event loop.
 * Lifetime: Objects live until the screen is rebuilt; no heap outside LVGL.
 * Related: ui/ps_ui.c, ui/ps_usb_banner.c, ui/screens.def, ui/widgets/ps_ui_nav.h
 */
#ifndef PS_SHELL_H
#define PS_SHELL_H

#include <stdbool.h>
#include <stdint.h>

#include "layout/ps_breakpoint.h"
#include "ui/ps_ui_types.h"
#include "ui/widgets/ps_ui_widgets.h"

#include "lvgl.h"

/* Called for both newly selected tabs and a re-tap of the current tab. */
typedef void (*ps_shell_nav_cb)(int32_t index);

void ps_shell_build(lv_obj_t *parent, const ps_ui_model *model, ps_breakpoint bp,
                    ps_shell_nav_cb on_nav);
/* Adds a top app bar to pages with header chrome. The widget owns its template state. */
lv_obj_t *ps_shell_top_app_bar(lv_obj_t *parent, const char *title, void (*back)(void *),
                               void *user);
lv_obj_t *ps_shell_content(void);
/* Layout-reserving USB strip slot above the screen page; NULL when hidden. */
lv_obj_t *ps_shell_usb_slot(void);
/* Opens the USB strip slot before the page, or returns the existing slot. */
lv_obj_t *ps_shell_usb_slot_open(void);
/* Deletes the USB strip slot, restoring the screen page to content index 2. */
void ps_shell_usb_slot_close(void);
void ps_shell_set_selected(int32_t index);
void ps_shell_banner(const char *text, bool error);
/* Repaint live model-derived shell indicators after a subject update. */
void ps_shell_sync_model(const ps_ui_model *model);

#endif /* PS_SHELL_H */
