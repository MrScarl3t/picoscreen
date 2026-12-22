/*
 * Purpose: Capability-gated filament dryer modal with presets and bounded gcode intents.
 * Ownership: Creates one modal subtree under caller layer; module owns session drying state.
 * Thread/reentrancy: Single UI thread only; callbacks run from LVGL events.
 * Allocation/lifetime: No heap; dialog pointer clears on delete; drying state persists to reset.
 * Related: ui/screens/ps_spools_dryer.c, ui/screens/ps_spools.c, ui/ps_ui_intent.h,
 * core/ps_intent.h
 */
#ifndef PS_MODAL_DRYER_H
#define PS_MODAL_DRYER_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_err.h"
#include "lvgl.h"

void ps_modal_dryer_open(lv_obj_t *parent);
bool ps_modal_dryer_is_drying(void);
int32_t ps_modal_dryer_temp_c(void);
void ps_modal_dryer_reset(void);
void ps_modal_dryer_command_completed(uint32_t tag, ps_err_t error);

#endif /* PS_MODAL_DRYER_H */
