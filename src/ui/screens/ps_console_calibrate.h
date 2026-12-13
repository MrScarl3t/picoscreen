/*
 * Purpose: Declares the console calibrate pane composition entry point.
 * Ownership: Caller owns the returned LVGL subtree.
 * Threading: Single UI thread only.
 * Lifetime: Borrowed LVGL object valid until the pane is rebuilt.
 * Related: ui/screens/ps_console_calibrate.c
 */
#ifndef PS_CONSOLE_CALIBRATE_H
#define PS_CONSOLE_CALIBRATE_H

#include "lvgl.h"

#include "ui/ps_ui.h"

lv_obj_t *ps_console_calibrate_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_CONSOLE_CALIBRATE_H */
