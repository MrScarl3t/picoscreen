/*
 * Purpose: Declares Console Macros tab pane and Terminal-only quick command row.
 * Ownership: Creates widgets under the caller's parent; static refs are pane-local.
 * Threading: Single UI thread only; macro clicks submit intents inline.
 * Lifetime: Widgets are LVGL-owned; static refs reset on pane delete.
 * Related: ui/screens/ps_console.c, ui/screens/ps_console_keyboard.h
 */
#ifndef PS_CONSOLE_MACROS_H
#define PS_CONSOLE_MACROS_H

#include "ui/ps_ui.h"

lv_obj_t *ps_console_quick_row(lv_obj_t *parent, lv_obj_t *input);
lv_obj_t *ps_console_macros_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_CONSOLE_MACROS_H */
