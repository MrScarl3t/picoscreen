/*
 * Purpose: Copies a live Moonraker session snapshot into the simulator model.
 * Ownership: Pure bridge; the caller owns the model and session.
 * Threading: Single-threaded; call between session steps and UI renders.
 * Lifetime: No allocation; copies snapshot and capability values.
 * Related: sim/picoscreen_sim.c, net/ps_session.h.
 */
#ifndef PS_LIVE_H
#define PS_LIVE_H

#include <stdbool.h>
#include <stdint.h>

#include "net/ps_session.h"
#include "ui/ps_ui_types.h"

/* Applies changed session state to the model; true when the UI should re-apply. */
bool ps_live_refresh(ps_ui_model *model, ps_session *session, int64_t now, uint64_t *sequence,
                     int32_t *link_seen, bool *stale_seen);

#endif /* PS_LIVE_H */
