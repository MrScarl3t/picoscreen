/*
 * Purpose: Compact MMU/AFC filament path status modal with neutral reported/unknown rows.
 * Ownership: Creates one self-contained modal subtree under the caller's layer parent.
 * Thread/reentrancy: Single UI thread only; all values are read from the retained model.
 * Allocation/lifetime: Widgets are LVGL-owned; no heap state and no stored pointers.
 * Related: ui/screens/ps_spools.c, ui/screens/ps_modals.c, core/ps_types.h
 */
#ifndef PS_MODAL_MMU_PATH_H
#define PS_MODAL_MMU_PATH_H

#include "ui/ps_ui.h"

#include "lvgl.h"

void ps_modal_mmu_path_open(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_MODAL_MMU_PATH_H */
