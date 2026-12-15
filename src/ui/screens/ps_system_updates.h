/*
 * Purpose: Row builders for the System > Updates available and up-to-date lists.
 * Ownership: Appends LVGL children to the caller's parent; owns no state.
 * Threading: Single UI thread only; button callbacks submit intents inline.
 * Lifetime: Returned widgets are owned by the caller's LVGL page tree.
 * Related: ps_system_updates.c, ps_system_updates_rows.c, ps_system_pages.c
 */
#ifndef PS_SYSTEM_UPDATES_H
#define PS_SYSTEM_UPDATES_H

#include <stdint.h>

#include "lvgl.h"

#include "ui/ps_ui_types.h"

void ps_system_updates_row_available(lv_obj_t *parent, uint8_t index,
                                     const ps_update_component *component);
void ps_system_updates_row_uptodate(lv_obj_t *parent, const ps_update_component *component);

#endif /* PS_SYSTEM_UPDATES_H */
