/*
 * Purpose: Owns global screen-lock, ambient (AOD), and fault-attention overlays.
 * Ownership: Overlay widgets live on lv_layer_top(); static state is UI-thread owned.
 * Threading: Single UI thread only; all calls are non-blocking.
 * Allocation/lifetime: LVGL-owned trees/timers; delete callbacks clear static pointers.
 * Related: ui/ps_ui.h, ui/ps_ui_intent.c, ui/ps_shell.c, app/ps_app_display.c
 */
#ifndef PS_OVERLAYS_H
#define PS_OVERLAYS_H

#include <stdbool.h>

#include "lvgl.h"
#include "ui/ps_ui_types.h"

/* Attaches lazy overlay roots to the layer_top parent (rebuild-safe). */
void ps_overlays_sync_motion(void);
void ps_overlays_attach(lv_obj_t *layer);

/* Refreshes lock/AOD/fault content from the latest UI model. */
void ps_overlays_update(const ps_ui_model *model);

/* Ambient display mode: NONE hides AOD; AOD shows the dimmed always-on overlay. */
typedef enum ps_ambient_overlay {
    PS_AMBIENT_OVERLAY_NONE = 0,
    PS_AMBIENT_OVERLAY_AOD
} ps_ambient_overlay_t;
void ps_overlays_set_ambient(ps_ambient_overlay_t mode);
bool ps_overlays_ambient_aod(void);

/* Local screen lock overlay; unlock requires holding the center button. */
void ps_overlays_set_locked(bool locked);
bool ps_overlays_locked(void);

/* Local fault overlay (E-STOP); model shutdown/runout conditions update it too. */
void ps_overlays_raise_fault(const char *reason);
bool ps_overlays_fault_active(void);

/* Pauses non-essential overlay animation while the display is dark. */
void ps_overlays_set_display_dark(bool dark);

#endif /* PS_OVERLAYS_H */
