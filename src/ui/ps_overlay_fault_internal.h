/* Purpose: Internal fault overlay entry points used by overlay modules. */
/* Ownership: Fault module owns its root and timers. */
/* Threading: Single UI thread. */
/* Lifetime: Overlay state remains valid while the top layer exists. */
/* Related: ui/ps_overlays.c, ui/ps_overlay_fault.c. */
#ifndef PS_OVERLAY_FAULT_INTERNAL_H
#define PS_OVERLAY_FAULT_INTERNAL_H
#include "lvgl.h"
#include "ui/ps_ui_types.h"
void ps_overlay_fault_attach(lv_obj_t *layer);
void ps_overlay_fault_update(const ps_ui_model *model);
void ps_overlay_fault_raise(const char *reason);
bool ps_overlay_fault_is_active(void);
void ps_overlay_fault_front(void);
#endif
