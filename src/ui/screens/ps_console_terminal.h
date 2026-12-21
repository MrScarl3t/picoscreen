/*
 * Purpose: Declares the console terminal pane with log buffer, input, and keyboard toggle.
 * Ownership: Caller owns the returned LVGL pane; terminal state is module-static.
 * Threading: Single UI thread only; input intents are queued via ps_ui_intent.
 * Lifetime: Widgets are LVGL-owned; fixed static log buffer, no heap.
 * Related: ui/screens/ps_console_terminal.c, ui/screens/ps_console.c
 */
#ifndef PS_CONSOLE_TERMINAL_H
#define PS_CONSOLE_TERMINAL_H

#include "lvgl.h"

#include "ui/ps_ui.h"

lv_obj_t *ps_console_terminal_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_console_terminal_reset(void);
void ps_console_terminal_tools(lv_obj_t *parent);

#endif /* PS_CONSOLE_TERMINAL_H */
