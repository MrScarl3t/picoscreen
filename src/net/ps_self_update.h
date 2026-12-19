/*
 * Purpose: Validate update identities and enforce safe update preconditions.
 * Ownership: Pure helpers; callers own all buffers and process execution.
 * Threading: Reentrant; no global state or blocking I/O.
 * Lifetime: Inputs are borrowed for the duration of each call.
 * Related: app/ps_app_updates.h, packaging/picoscreen-self-update.sh.
 */
#ifndef PS_SELF_UPDATE_H
#define PS_SELF_UPDATE_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    PS_UPDATE_CHANNEL_STABLE = 0,
    PS_UPDATE_CHANNEL_BETA = 1,
    PS_UPDATE_CHANNEL_NIGHTLY = 2,
} ps_update_channel;

const char *ps_update_channel_name(ps_update_channel channel);
bool ps_update_channel_parse(const char *text, ps_update_channel *out);
/* Returns -1/0/1 numerically; 2 means either input is invalid. */
int ps_update_version_compare(const char *left, const char *right);
bool ps_update_identity_changed(const char *installed_version, const char *installed_commit,
                                const char *available_version, const char *available_commit);
bool ps_update_install_allowed(bool policy_allowed, bool printing, bool paused, bool state_known,
                               bool request_fresh, bool install_busy);
bool ps_update_manifest_url(const char *base, ps_update_channel channel, char *out,
                            size_t out_size);

#endif
