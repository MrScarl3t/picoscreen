/*
 * Purpose: Fetch and parse a selected release channel over verified HTTPS.
 * Ownership: Caller owns the check handle and copied result.
 * Threading: Single poll-loop owner. No callbacks or worker threads.
 * Lifetime: One downloader child per check; cancel before dropping a handle.
 * Related: net/ps_self_update.h and docs/UPDATE_MANIFEST.md.
 */
#ifndef PS_APP_SELF_UPDATE_H
#define PS_APP_SELF_UPDATE_H

#include <stdint.h>

#include "core/ps_err.h"
#include "net/ps_self_update.h"

typedef struct ps_app_self_update_check ps_app_self_update_check;

typedef struct ps_app_self_update_release {
    char version[21];
    char commit[41];
    char tar_sha256[65];
    char installed_version[21];
    char installed_commit[41];
    char isa[8];
    char tier[12];
} ps_app_self_update_release;

/* Pass a NULL handle initially. Passing NULL or an empty URL uses the default. */
ps_err_t ps_app_self_update_begin(ps_app_self_update_check **check, ps_update_channel channel,
                                  const char *url, const char *isa, const char *tier, int64_t now);
/* Readable output and next timer for the poll loop. Idle values are -1 and 0. */
int ps_app_self_update_fd(const ps_app_self_update_check *check);
int64_t ps_app_self_update_deadline(const ps_app_self_update_check *check);
/* Returns INCOMPLETE until the child and its output finish. Terminal results free the handle. */
ps_err_t ps_app_self_update_poll(ps_app_self_update_check **check, int64_t now,
                                 ps_app_self_update_release *release);
/* Marks an obsolete result and stops its child on the next poll. */
void ps_app_self_update_invalidate(ps_app_self_update_check *check);
/* Shutdown only. Stops and reaps synchronously. */
void ps_app_self_update_cancel(ps_app_self_update_check **check);

/* Used by the downloader and offline contract tests; accepts at most 16384 bytes. */
ps_err_t ps_app_self_update_parse(const char *json, size_t size, ps_update_channel channel,
                                  const char *isa, const char *tier,
                                  ps_app_self_update_release *release);
#endif
