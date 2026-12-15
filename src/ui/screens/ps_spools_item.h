/*
 * Purpose: Declares the Spoolman inventory item modal with weight and mount actions.
 * Ownership: Creates one modal subtree under caller layer; retains only static ids.
 * Thread/reentrancy: Single UI thread only; callbacks submit intents via ps_ui_intent.
 * Allocation/lifetime: Widgets self-delete; static state clears on dialog delete.
 * Related: ui/screens/ps_spools_cards.c, ui/screens/ps_spools_host.h, ui/ps_ui_intent.h
 */
#ifndef PS_SPOOLS_ITEM_H
#define PS_SPOOLS_ITEM_H

#include <stdint.h>

#include "ui/ps_ui.h"

#include "lvgl.h"

/* Opens the Spoolman item modal for spool_id; slot_index is used by Edit. */
void ps_spools_item_open(lv_obj_t *parent, const ps_ui_ctx *ctx, uint32_t spool_id,
                         uint8_t slot_index);

#endif /* PS_SPOOLS_ITEM_H */
