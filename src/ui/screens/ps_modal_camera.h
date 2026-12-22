/*
 * Purpose: Capability-gated camera modal with honest offline placeholder and local controls.
 * Ownership: Creates one modal subtree under caller layer; module owns bounded static UI state.
 * Thread/reentrancy: Single UI thread only; callbacks run from LVGL events.
 * Allocation/lifetime: No heap; state resets on dialog delete; widgets are LVGL-owned.
 * Related: ui/screens/ps_home.c, ui/screens/ps_modals.h, core/ps_types.h, ui/ps_ui_intent.h
 */
#ifndef PS_MODAL_CAMERA_H
#define PS_MODAL_CAMERA_H

#include "ui/ps_ui.h"

bool ps_modal_camera_available(const ps_ui_model *model);
void ps_modal_camera_open(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_MODAL_CAMERA_H */
