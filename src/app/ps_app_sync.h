/*
 * Purpose: Copies live Moonraker session state into the UI model.
 * Ownership: Pure bridge; the caller owns the model and session.
 * Threading: Single-threaded; call between session steps and UI renders.
 * Lifetime: No allocation; copies snapshot and capability values.
 * Related: app/ps_app.c, sim/picoscreen_sim.c, net/ps_session.h.
 */
#ifndef PS_APP_SYNC_H
#define PS_APP_SYNC_H

#include <stdbool.h>
#include <stdint.h>

#include "net/ps_session.h"
#include "ui/ps_ui_types.h"

/* Applies changed session state to the model; true when the UI should re-apply. */
bool ps_app_model_sync(ps_ui_model *model, ps_session *session, int64_t now, uint64_t *sequence,
                       int32_t *link_seen, bool *stale_seen);

#endif /* PS_APP_SYNC_H */
