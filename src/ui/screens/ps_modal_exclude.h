/*
 * Purpose: Exclude Object modal with a 2D build-plate map, object list, and confirmation.
 * Ownership: Modal creates its own LVGL subtree under the given parent/layer.
 * Thread/reentrancy: Single UI thread only; callbacks run in the LVGL event loop.
 * Allocation/lifetime: No heap; widgets self-delete and pending name is static storage.
 * Related: ui/screens/ps_print_active.c, ui/ps_ui_intent.h, libs/m3e/ps_ui_m3_modal.h
 */
#ifndef PS_MODAL_EXCLUDE_H
#define PS_MODAL_EXCLUDE_H

#include "ui/ps_ui.h"

void ps_modal_exclude(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_MODAL_EXCLUDE_H */
