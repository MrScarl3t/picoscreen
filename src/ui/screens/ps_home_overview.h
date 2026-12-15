/*
 * Purpose: Renders the lightweight Home overview card replacing the graph when disabled.
 * Ownership: Caller owns the returned LVGL subtree; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; values bind to global subjects where live.
 * Related: ui/screens/ps_home.c, ui/ps_subjects.h, ui/screens/ps_system_pages.h
 */
#ifndef PS_HOME_OVERVIEW_H
#define PS_HOME_OVERVIEW_H

#include "lvgl.h"

#include "ui/ps_ui.h"

/* overview_mode: 1 Printer status, 2 Quick actions, 3 Host status. */
lv_obj_t *ps_home_overview_card(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_HOME_OVERVIEW_H */
