/*
 * Purpose: Bridges cached printer capabilities between printer profiles, session, and UI model.
 * Ownership: Mutates only the caller-owned ps_app and printer profile cache store.
 * Threading: Single-threaded app/UI owner; no synchronization and no heap allocations.
 * Lifetime: All strings are copied into fixed-size fields; profile cache persists on disk.
 * Related: config/ps_printers.h, net/ps_session.h, ui/ps_ui_types.h.
 */
#ifndef PS_APP_CAPS_H
#define PS_APP_CAPS_H

#include <stdbool.h>

struct ps_app;

/* Loads the active profile's cached capabilities into the UI model, clearing stale bits. */
void ps_app_caps_apply_model(struct ps_app *app);
/* Seeds session capability/server/kinematics fields from the active cache before start. */
void ps_app_caps_seed_session(struct ps_app *app);
/* Merges live session capabilities into the active profile cache when live and changed. */
bool ps_app_caps_persist(struct ps_app *app, bool live);

#endif /* PS_APP_CAPS_H */
