/*
 * Purpose: Declares the console touch keyboard composition entry point.
 * Ownership: Caller owns the returned LVGL subtree.
 * Threading: Single UI thread only.
 * Lifetime: Borrowed LVGL object valid until the console pane is rebuilt.
 * Related: ui/screens/ps_console_keyboard.c
 */
#ifndef PS_CONSOLE_KEYBOARD_H
#define PS_CONSOLE_KEYBOARD_H

#include "lvgl.h"

#include "ui/ps_ui.h"

lv_obj_t *ps_console_keyboard(lv_obj_t *parent, lv_obj_t *textarea, const ps_ui_ctx *ctx);

/* Macro picker button; names must stay valid (bounded static storage) for the screen lifetime. */
lv_obj_t *ps_console_macros_button(lv_obj_t *parent, const char *const *names, int count);

#endif /* PS_CONSOLE_KEYBOARD_H */
