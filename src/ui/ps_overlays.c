/*
 * Purpose: Facade for screen-lock, ambient (AOD), and fault overlays.
 * Ownership: Stateless facade; each overlay module owns its static widgets/timers.
 * Threading: Single UI thread only; all calls are non-blocking.
 * Allocation/lifetime: Delegates to overlay modules; no heap in this file.
 * Related: ui/ps_overlays.h, ui/ps_overlay_*.c, ui/ps_ui.c
 */
#include "ui/ps_overlays.h"

#include "lvgl.h"

void ps_overlay_lock_attach(lv_obj_t *layer);
void ps_overlay_lock_update(const ps_ui_model *model);
void ps_overlay_lock_set(bool locked);
bool ps_overlay_lock_is_locked(void);

void ps_overlay_aod_attach(lv_obj_t *layer);
void ps_overlay_aod_update(const ps_ui_model *model);
void ps_overlay_aod_set(bool show);
bool ps_overlay_aod_active(void);

void ps_overlay_fault_attach(lv_obj_t *layer);
void ps_overlay_fault_update(const ps_ui_model *model);
void ps_overlay_fault_raise(const char *reason);
bool ps_overlay_fault_is_active(void);
void ps_overlay_lock_set_display_dark(bool dark);

void ps_overlays_attach(lv_obj_t *layer) {
    if (!layer)
        return;
    ps_overlay_aod_attach(layer);
    ps_overlay_lock_attach(layer);
    ps_overlay_fault_attach(layer);
}

void ps_overlays_update(const ps_ui_model *model) {
    if (!model)
        return;
    ps_overlay_lock_update(model);
    ps_overlay_fault_update(model);
    ps_overlay_aod_update(model);
}

void ps_overlays_set_ambient(ps_ambient_overlay_t mode) {
    ps_overlay_aod_set(mode == PS_AMBIENT_OVERLAY_AOD);
}

bool ps_overlays_ambient_aod(void) {
    return ps_overlay_aod_active();
}

void ps_overlays_set_locked(bool locked) {
    ps_overlay_lock_set(locked);
}

bool ps_overlays_locked(void) {
    return ps_overlay_lock_is_locked();
}

void ps_overlays_raise_fault(const char *reason) {
    ps_overlay_fault_raise(reason);
}

bool ps_overlays_fault_active(void) {
    return ps_overlay_fault_is_active();
}

void ps_overlays_set_display_dark(bool dark) {
    ps_overlay_lock_set_display_dark(dark);
}
