/*
 * Purpose: Binds a guarded install request to the release the user saw.
 * Ownership: Caller owns request storage and reaps any launched helper child.
 * Threading: Single poll-loop owner. No wizard or screen calls this directly.
 * Lifetime: Confirmation expires and is consumed on successful launch.
 * Related: app/ps_app_updates.h and packaging/picoscreen-self-update.sh.
 */
#ifndef PS_APP_SELF_UPDATE_INSTALL_H
#define PS_APP_SELF_UPDATE_INSTALL_H

#include <sys/types.h>

#include "app/ps_app_self_update.h"
#include "config/ps_policy.h"
#include "config/ps_settings.h"

#define PS_APP_UPDATE_PRINT_QUERY "/printer/objects/query?webhooks=state&print_stats=state"
#define PS_APP_UPDATE_OFFER_MAX_AGE_MS 60000

typedef struct ps_app_update_print_sample {
    /* Timestamp of the dedicated request's start, not a generic status notification. */
    int64_t request_ms;
    uint16_t port;
    bool idle;
} ps_app_update_print_sample;

typedef struct ps_app_update_offer {
    ps_app_self_update_release release;
    uint64_t generation;
    int64_t checked_ms;
    ps_update_channel channel;
    uint16_t port;
    char manifest_url[PS_SETTING_STRING_MAX];
    char policy_path[PS_POLICY_PATH_MAX];
    bool policy_optional;
    bool policy_allowed;
} ps_app_update_offer;

typedef struct ps_app_update_confirmation {
    ps_app_update_offer offer;
    int64_t opened_ms;
    bool pending;
    bool requires_unknown_consent;
} ps_app_update_confirmation;

/* Parse only the body from PS_APP_UPDATE_PRINT_QUERY. Non-idle and malformed data fail closed. */
bool ps_app_update_print_sample_parse(const char *body, size_t size, uint16_t port,
                                      int64_t request_ms, ps_app_update_print_sample *sample);
bool ps_app_update_offer_same(const ps_app_update_offer *a, const ps_app_update_offer *b);
bool ps_app_update_absolute_path(const char *path, size_t limit);
bool ps_app_update_policy_path_valid(const char *path);
ps_err_t ps_app_update_prepare(const ps_app_update_offer *offer,
                               const ps_app_update_print_sample *sample, int64_t now,
                               ps_app_update_confirmation *out);
ps_err_t ps_app_update_confirm(ps_app_update_confirmation *confirmation,
                               const ps_app_update_offer *current,
                               const ps_app_update_print_sample *fresh, int64_t now,
                               bool allow_unknown);
/* Pass the validated confirmation and explicit user consent from the same poll-loop callback. */
ps_err_t ps_app_update_launch(ps_app_update_confirmation *confirmation,
                              const ps_app_update_offer *current,
                              const ps_app_update_print_sample *fresh, int64_t now,
                              bool allow_unknown, pid_t *child);
#endif
