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
#include "ui/widgets/ps_ui_widgets.h"

uint8_t ps_system_updates_count(const ps_ui_model *model);
lv_obj_t *ps_system_updates_row(lv_obj_t *parent, const char *name, const char *detail);
lv_obj_t *ps_system_updates_action(lv_obj_t *row, const char *label, int32_t min_width,
                                   ps_ui_m3_button_variant_t variant, lv_event_cb_t cb, void *data);
void ps_system_updates_status(lv_obj_t *row, const char *label, bool current);
void ps_system_updates_row_available(lv_obj_t *parent, uint8_t index,
                                     const ps_update_component *component);
void ps_system_updates_row_uptodate(lv_obj_t *parent, const ps_update_component *component);

#endif /* PS_SYSTEM_UPDATES_H */
