/*
 * Purpose: Modals translation unit: the temperature dialog now lives in ps_modal_temp.c.
 * Ownership: Each modal owns its subtree; callback state is freed on delete.
 * Threading: Single UI thread only.
 * Lifetime: Modal objects self-delete on close; no heap survives the dialog.
 * Related: ui/screens/ps_modal_temp.c, ui/screens/ps_modals_actions.c, libs/m3e/m3e_modal.h
 */
#include "ui/screens/ps_modals.h"

/* The remaining ps_modal_* entries are implemented in ps_modals_actions.c. */
