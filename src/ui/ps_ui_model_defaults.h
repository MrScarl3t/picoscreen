/* Purpose: Reset a UI model to deterministic defaults.
 * Ownership: Caller owns the model; this helper writes only model fields.
 * Threading: UI thread only; not reentrant.
 * Lifetime: No allocation; valid for the supplied model lifetime.
 * Related: ui/ps_ui.c, ui/ps_ui_types.h
 */
#ifndef PS_UI_MODEL_DEFAULTS_H
#define PS_UI_MODEL_DEFAULTS_H
#include "ui/ps_ui_types.h"
void ps_ui_model_defaults_reset(ps_ui_model *model);
#endif
