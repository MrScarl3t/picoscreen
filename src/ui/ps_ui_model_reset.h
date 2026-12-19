/*
 * Purpose: Reset diagnostic counters in the UI model.
 * Ownership: Caller owns the model; this helper only writes its diagnostic block.
 * Threading: UI thread only; not reentrant.
 * Lifetime: No allocation; valid for the lifetime of the supplied model.
 * Related: ui/ps_ui.h, ui/ps_ui_model_reset.c
 */
#ifndef PS_UI_MODEL_RESET_H
#define PS_UI_MODEL_RESET_H

#include "ui/ps_ui_types.h"

void ps_ui_reset_diag(ps_diag *diag);

#endif
