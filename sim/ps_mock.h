/*
 * Purpose: Deterministic offline mock model for the simulator and snapshot CLI.
 * Ownership: Caller owns the model; helpers only fill it.
 * Threading: Pure value fill; no globals.
 * Lifetime: Strings are copied into fixed arrays.
 * Related: sim/picoscreen_sim.c, ui/ps_ui_types.h
 */
#ifndef PS_MOCK_H
#define PS_MOCK_H

#include <stdbool.h>
#include <stdint.h>

#include "ui/ps_ui_types.h"

/* Fills a complete model. `printing` selects idle vs active print content. */
void ps_mock_fill(ps_ui_model *model, bool printing, bool full_caps);

#endif /* PS_MOCK_H */
