/*
 * Purpose: Applies and persists the discovered device profile (device.cfg) around device open.
 * Ownership: Mutates only the caller-owned ps_app; no global state.
 * Threading: Single-threaded startup/UI thread; saves are bounded atomic file writes.
 * Lifetime: Configuration lives inside ps_app; fixed stack buffers only, no heap.
 * Related: config/ps_device_cfg.h, app/ps_app.c, layout/ps_layout.h.
 */
#ifndef PS_APP_DEVICE_H
#define PS_APP_DEVICE_H

#include <stdbool.h>
#include <stdint.h>

struct ps_app;

/* Loads/creates device.cfg and applies persisted fallbacks before device open.
 * Returns true when config settings changed and should be marked dirty. */
bool ps_app_device_prepare(struct ps_app *app);
/* Mirrors opened fb/touch/backlight/rotation values into device.cfg and saves on change. */
void ps_app_device_sync(struct ps_app *app);
/* Updates persisted rotation and diagonal from current settings; saves when ready. */
void ps_app_device_sync_settings(struct ps_app *app);
/* Updates the persisted rotation field and saves if the profile is ready. */
void ps_app_device_set_rotation(struct ps_app *app, int32_t rotation);
/* Updates the persisted diagonal (auto-resolved when zero) and saves if ready. */
void ps_app_device_set_diagonal(struct ps_app *app, int32_t tenths);
/* Saves device.cfg when ready and reports write errors to stderr. */
void ps_app_device_save(struct ps_app *app);

#endif /* PS_APP_DEVICE_H */
