/*
 * Purpose: Maps session link state and snapshots onto the UI model.
 * Ownership: Mutates only the caller's model and change-tracking values.
 * Threading: Single-threaded; no I/O of its own.
 * Lifetime: No allocation; all values are copied.
 * Related: app/ps_app_sync.h, net/ps_session.c.
 */
#include "app/ps_app_sync.h"

#include <string.h>

#include "core/ps_time.h"

static int32_t link_state(const ps_session *session, int64_t now) {
    const ps_session_status *status = ps_session_status_get(session);
    if (status == NULL) {
        return PS_LINK_DISCONNECTED;
    }
    if (status->state == PS_SESSION_LIVE) {
        return ps_session_is_stale(session, now) ? PS_LINK_STALE : PS_LINK_LIVE;
    }
    if (status->state == PS_SESSION_CONNECTING || status->state == PS_SESSION_DISCOVERING ||
        status->state == PS_SESSION_SUBSCRIBING) {
        return PS_LINK_CONNECTING;
    }
    return PS_LINK_DISCONNECTED;
}

bool ps_app_model_sync(ps_ui_model *model, ps_session *session, int64_t now, uint64_t *sequence,
                       int32_t *link_seen, bool *stale_seen) {
    const ps_snapshot *snapshot;
    int32_t link;
    bool stale;
    if (model == NULL || session == NULL || sequence == NULL || link_seen == NULL ||
        stale_seen == NULL) {
        return false;
    }
    ps_session_step(session, now);
    snapshot = ps_session_snapshot_get(session);
    if (snapshot == NULL) {
        return false;
    }
    link = link_state(session, now);
    stale = link == PS_LINK_STALE;
    {
        bool meta_changed = model->generation != session->generation ||
                            model->control_enabled != session->control_enabled;
        if (snapshot->sequence == *sequence && link == *link_seen && stale == *stale_seen &&
            !meta_changed) {
            return false;
        }
    }
    if (snapshot->sequence != *sequence) {
        m3e_mode_t theme = model->theme;
        uint32_t seed = model->seed;
        int32_t rotation = model->rotation;
        int32_t screen = model->active_screen;
#if PS_TIER_ID >= 3
        ps_spools spools = model->spools;
#endif
#if PS_TIER_ID >= 4
        ps_update_status updates = model->updates;
        ps_power_devices power = model->power;
#endif
#if PS_TIER_ID >= 5
        ps_diag diag = model->diag;
#endif
        memset(model, 0, sizeof(*model));
        model->theme = theme;
        model->seed = seed;
        model->rotation = rotation;
        model->active_screen = screen;
#if PS_TIER_ID >= 3
        model->spools = spools;
#endif
#if PS_TIER_ID >= 4
        model->updates = updates;
        model->power = power;
#endif
#if PS_TIER_ID >= 5
        model->diag = diag;
#endif
        model->snap = *snapshot;
        model->caps = session->capabilities;
        model->firmware = session->server.firmware;
        model->eta_s = snapshot->estimated_total_s > snapshot->print_duration_s
                           ? snapshot->estimated_total_s - snapshot->print_duration_s
                           : 0;
    }
    model->generation = session->generation;
    model->control_enabled = session->control_enabled;
    model->link_state = link;
    model->link_stale = stale;
    *sequence = snapshot->sequence;
    *link_seen = link;
    *stale_seen = stale;
    return true;
}
