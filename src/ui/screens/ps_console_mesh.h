/*
 * Purpose: Declares the Console Bed Mesh pane with live data, profile actions.
 * Ownership: Caller owns the returned LVGL subtree; module keeps one active pane ref.
 * Threading: Single UI thread; mesh updates observe lv_subject and defer rebuilds.
 * Lifetime: Returned widgets are LVGL-owned; statics reset on pane delete.
 * Related: ui/screens/ps_console_calibrate.c, ui/ps_subjects.h, libs/m3e/ps_ui_m3_viz.h
 */
#ifndef PS_CONSOLE_MESH_H
#define PS_CONSOLE_MESH_H

#include "lvgl.h"

#include "ui/ps_ui.h"

lv_obj_t *ps_console_mesh_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_CONSOLE_MESH_H */
