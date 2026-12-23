/*
 * Purpose: Declares the Print statistics modal computed from bounded print history.
 * Ownership: Modal creates and owns its LVGL subtree under the supplied layer.
 * Threading: Single UI thread; callbacks fire in the LVGL loop.
 * Lifetime: Modal objects self-delete on close; no retained heap state.
 * Related: ui/screens/ps_modals.c, ui/screens/ps_print.c, ui/ps_ui_types.h
 */
#ifndef PS_MODAL_STATS_H
#define PS_MODAL_STATS_H

#include "ui/ps_ui.h"

void ps_modal_stats(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_modal_stats_pressed(lv_event_t *e);

#endif /* PS_MODAL_STATS_H */
