/*
 * Purpose: Declares the Home graph card composition entry point.
 * Ownership: Caller owns the returned LVGL subtree.
 * Threading: Single UI thread only.
 * Lifetime: Borrowed LVGL object valid until the screen is rebuilt.
 * Related: ui/screens/ps_home_graph.c
 */
#ifndef PS_HOME_GRAPH_H
#define PS_HOME_GRAPH_H

#include "lvgl.h"

#include "ui/ps_ui.h"

lv_obj_t *ps_home_graph_card(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_HOME_GRAPH_H */
