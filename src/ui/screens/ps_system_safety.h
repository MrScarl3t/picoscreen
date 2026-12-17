/*
 * Purpose: Declares the System Safety & UI Behavior subpage builder.
 * Ownership: Appends LVGL content to caller's container; settings state lives in model/ps_ui.
 * Threading: Single UI thread only; setting rebuilds defer via lv_async_call.
 * Lifetime: All widgets are LVGL-owned by the subpage container; no heap state.
 * Related: ui/screens/ps_system_safety.c, ps_system_pages.c, ps_system_pages_int.h
 */
#ifndef PS_SYSTEM_SAFETY_H
#define PS_SYSTEM_SAFETY_H

#include "ui/ps_ui.h"

void ps_system_build_safety_page(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_SYSTEM_SAFETY_H */
