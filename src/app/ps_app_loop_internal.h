/*
 * Purpose: Shares app loop UI synchronization and model fingerprint contracts.
 * Ownership: Mutates the caller's app or model only.
 * Threading: Single app poll-loop owner.
 * Lifetime: No allocation; borrowed model lives throughout the call.
 * Related: app/ps_app_loop.c, app/ps_app_loop_ui.c.
 */
#ifndef PS_APP_LOOP_INTERNAL_H
#define PS_APP_LOOP_INTERNAL_H

#include "app/ps_app_internal.h"

uint64_t ps_app_loop_model_fingerprint(const ps_ui_model *model);
void ps_app_loop_sync_ui(ps_app *app);

#endif /* PS_APP_LOOP_INTERNAL_H */
