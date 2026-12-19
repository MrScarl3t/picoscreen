/*
 * Purpose: Advances fresh print checks and helper launch without blocking.
 * Ownership: Caller owns the opaque flow through its handle.
 * Threading: Single poll-loop owner. No screen calls are installed here.
 * Lifetime: Allocated on the first install request, freed at app shutdown.
 * Related: app/ps_app_self_update_install.h and packaging/picoscreen-self-update.sh.
 */
#ifndef PS_APP_SELF_UPDATE_FLOW_H
#define PS_APP_SELF_UPDATE_FLOW_H

#include "app/ps_app_self_update_install.h"

typedef struct ps_app_update_flow ps_app_update_flow;

typedef enum ps_app_update_stage {
    PS_APP_UPDATE_IDLE = 0,
    PS_APP_UPDATE_PREPARING,
    PS_APP_UPDATE_CONFIRMATION,
    PS_APP_UPDATE_CONFIRMING,
    PS_APP_UPDATE_LAUNCHING,
    PS_APP_UPDATE_ACCEPTED,
    PS_APP_UPDATE_FAILED,
    PS_APP_UPDATE_UNKNOWN,
} ps_app_update_stage;

typedef struct ps_app_update_progress {
    ps_app_update_stage stage;
    ps_err_t error;
    int32_t offer_id;
    bool requires_unknown_consent;
} ps_app_update_progress;

/* Call only on explicit user request, with an offer rebuilt from current app settings. */
ps_err_t ps_app_update_flow_request(ps_app_update_flow **flow, const ps_app_update_offer *offer,
                                    int64_t now);
/* Call only after explicit user consent, using a newly rebuilt current offer. */
ps_err_t ps_app_update_flow_accept(ps_app_update_flow *flow, const ps_app_update_offer *offer,
                                   int32_t offer_id, int64_t now, bool allow_unknown);
bool ps_app_update_flow_cancel(ps_app_update_flow *flow, int32_t offer_id);
ps_app_update_progress ps_app_update_flow_progress(const ps_app_update_flow *flow);
int ps_app_update_flow_fd(const ps_app_update_flow *flow);
short ps_app_update_flow_events(const ps_app_update_flow *flow);
int64_t ps_app_update_flow_deadline(const ps_app_update_flow *flow, int64_t now);
bool ps_app_update_flow_step(ps_app_update_flow *flow, const ps_app_update_offer *offer,
                             int64_t now);
void ps_app_update_flow_close(ps_app_update_flow **flow);

#endif
