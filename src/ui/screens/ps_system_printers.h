/* Purpose: Builds the System Printers subpage for saved profile management.
 * Ownership: Appends LVGL content to caller's body; modal inputs are module-static.
 * Threading: Single UI thread only; profile changes go through config/ps_printers.
 * Lifetime: Widgets are LVGL-owned; fixed static buffers only, no heap.
 * Related: config/ps_printers.h, ui/screens/ps_system_printers.c, ps_system_pages.c
 */
#ifndef PS_SYSTEM_PRINTERS_H
#define PS_SYSTEM_PRINTERS_H

#include "ui/ps_ui.h"

void ps_system_build_printers_page(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_SYSTEM_PRINTERS_H */
