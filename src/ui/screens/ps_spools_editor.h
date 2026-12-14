/*
 * Purpose: Declares the Spools tab full-frame editor modal (filament picker + Load/Swap/Eject).
 * Ownership: Creates one self-contained modal subtree under the caller's layer parent.
 * Threading: Single UI thread only; callbacks fire in the LVGL loop.
 * Lifetime: Modal objects and static pick state self-delete with the dialog; no heap.
 * Related: ui/screens/ps_spools.c, ui/screens/ps_modals.h, libs/m3e/m3e_modal.h
 */
#ifndef PS_SPOOLS_EDITOR_H
#define PS_SPOOLS_EDITOR_H

#include "ui/ps_ui.h"

#include "lvgl.h"

/* Opens the active spool editor over `parent` (normally ps_ui_layer()). */
void ps_spool_editor_open(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_SPOOLS_EDITOR_H */
