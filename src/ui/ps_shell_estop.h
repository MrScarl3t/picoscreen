/*
 * Purpose: Build the shell emergency-stop control.
 * Ownership: Returned LVGL object belongs to the supplied parent.
 * Threading: UI thread only; not reentrant.
 * Lifetime: LVGL owns the returned object after insertion.
 * Related: ui/ps_shell.c, ui/ps_ui_intent.h
 */
#ifndef PS_SHELL_ESTOP_H
#define PS_SHELL_ESTOP_H

#include "lvgl.h"

lv_obj_t *ps_shell_build_estop(lv_obj_t *parent, bool full_width, bool narrow);

#endif
