/*
 * Purpose: Declares the console touch keyboard plus the macro registry/modal entry points.
 * Ownership: Caller owns the returned LVGL subtrees; the registry is module-static.
 * Threading: Single UI thread only.
 * Lifetime: Macro name pointers stay valid until the next ps_console_macros_load.
 * Related: ui/screens/ps_console_keyboard.c
 */
#ifndef PS_CONSOLE_KEYBOARD_H
#define PS_CONSOLE_KEYBOARD_H

#include "lvgl.h"

#include "ui/ps_ui.h"

lv_obj_t *ps_console_keyboard(lv_obj_t *parent, lv_obj_t *textarea, const ps_ui_ctx *ctx);

/* Builds the macro registry; returns the quick-row count (canonical six + clean macros). */
int ps_console_macros_load(const ps_ui_ctx *ctx);
const char *ps_console_macro_quick(int index);

/* Macro picker button; the modal lists every macro and marks internal ones. */
lv_obj_t *ps_console_macros_button(lv_obj_t *parent);

#endif /* PS_CONSOLE_KEYBOARD_H */
