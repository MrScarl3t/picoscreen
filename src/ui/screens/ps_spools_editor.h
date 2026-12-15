/*
 * Purpose: Declares the Spools editor modal (presets, custom/quick picker, draft Save, intents).
 * Ownership: Creates one self-contained modal subtree under the caller's layer parent.
 * Threading: Single UI thread only; callbacks fire in the LVGL loop.
 * Lifetime: Modal objects and static pick state self-delete with the dialog; bounded static.
 * Related: ui/screens/ps_spools.c, ps_spools_host.h, ps_spools_pick.h, ps_modals.h
 */
#ifndef PS_SPOOLS_EDITOR_H
#define PS_SPOOLS_EDITOR_H

#include "ui/ps_ui.h"

#include "lvgl.h"

/* Opens the active/first spool editor over `parent` (normally ps_ui_layer()). */
void ps_spool_editor_open(lv_obj_t *parent, const ps_ui_ctx *ctx);
/* Opens the editor for a specific host-local slot index. */
void ps_spool_editor_open_slot(lv_obj_t *parent, const ps_ui_ctx *ctx, uint8_t slot_index);

#endif /* PS_SPOOLS_EDITOR_H */
