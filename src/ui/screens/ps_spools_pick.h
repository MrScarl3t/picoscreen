/*
 * Purpose: Declares the Quick-Pick from Spoolman modal used by the spool editor.
 * Ownership: Creates one modal subtree under caller layer; callback pointer is borrowed.
 * Thread/reentrancy: Single UI thread only; invokes callback after closing the modal.
 * Allocation/lifetime: Widgets self-delete; static dialog state clears on dialog delete.
 * Related: ui/screens/ps_spools_editor.c, ui/screens/ps_spools_host.h, core/ps_spools.h
 */
#ifndef PS_SPOOLS_PICK_H
#define PS_SPOOLS_PICK_H

#include "core/ps_spools.h"
#include "ui/ps_ui.h"

#include "lvgl.h"

typedef void (*ps_spool_pick_cb)(const ps_spool *spool, void *user);

/* Opens the quick picker; invokes cb with the chosen spool after closing. */
void ps_spools_pick_open(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_spool_pick_cb cb, void *user);

#endif /* PS_SPOOLS_PICK_H */
