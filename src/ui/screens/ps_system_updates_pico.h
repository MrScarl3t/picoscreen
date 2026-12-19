/*
 * Purpose: Builds the PicoScreen self-update status card.
 * Ownership: Appends LVGL widgets; owns no persistent state or heap.
 * Threading: Single UI thread; callbacks use the UI facade only.
 * Lifetime: Created widgets belong to the supplied LVGL parent.
 * Related: ps_system_updates.c, ps_ui_types.h, app self-update bridge.
 */
#ifndef PS_SYSTEM_UPDATES_PICO_H
#define PS_SYSTEM_UPDATES_PICO_H

#include "lvgl.h"

#include "ui/ps_ui_types.h"

void ps_system_updates_build_pico(lv_obj_t *parent, const ps_ui_model *model, bool managed);

#endif
