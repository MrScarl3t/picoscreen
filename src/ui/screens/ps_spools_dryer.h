/*
 * Purpose: Spools toolbar dryer pill that opens the capability-gated filament dryer modal.
 * Ownership: Creates one button under caller toolbar parent; reads module drying state.
 * Thread/reentrancy: Single UI thread only; click callback runs in LVGL loop.
 * Allocation/lifetime: Returned widget is LVGL-owned; returns NULL when dryer cap absent.
 * Related: ui/screens/ps_modal_dryer.h, ui/screens/ps_spools.c, ui/ps_ui.h
 */
#ifndef PS_SPOOLS_DRYER_H
#define PS_SPOOLS_DRYER_H

#include "ui/ps_ui.h"

lv_obj_t *ps_spools_dryer_button(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_SPOOLS_DRYER_H */
