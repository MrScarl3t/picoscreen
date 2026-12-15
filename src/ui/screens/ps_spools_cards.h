/*
 * Purpose: Renders one Spools slot card with a filament-coloured ring and tap routing.
 * Ownership: Creates card children under parent; widgets are owned by the caller's tree.
 * Thread/reentrancy: Single UI thread only; callbacks use ps_ui_ctx_get().
 * Allocation/lifetime: Borrowed slot pointer; no heap or retained widget state.
 * Related: ui/screens/ps_spools.c, ui/screens/ps_spools_editor.h, ps_spools_item.h
 */
#ifndef PS_SPOOLS_CARDS_H
#define PS_SPOOLS_CARDS_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#include "ui/screens/ps_spools_host.h"

/* Builds a slot card with a ring_px gauge; inventory cards open the Spoolman item modal. */
lv_obj_t *ps_spools_card_create(lv_obj_t *parent, const ps_spool_host_slot *slot, bool list,
                                bool fill, bool inventory, int32_t ring_px);

#endif /* PS_SPOOLS_CARDS_H */
