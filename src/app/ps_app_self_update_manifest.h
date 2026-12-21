/*
 * Purpose: Shares manifest limits and validators with the downloader.
 * Ownership: Returned ISA and tier names are static.
 * Threading: Pure validation helpers are reentrant.
 * Lifetime: Supplied URLs and names are borrowed during each call.
 * Related: app/ps_app_self_update.h and packaging/get-picoscreen.sh.
 */
#ifndef PS_APP_SELF_UPDATE_MANIFEST_H
#define PS_APP_SELF_UPDATE_MANIFEST_H

#include <stdbool.h>
#include <stddef.h>

#define PS_UPDATE_MANIFEST_MAX 16384u

const char *ps_app_update_manifest_isa(const char *text);
const char *ps_app_update_manifest_tier(const char *text);
bool ps_app_update_manifest_https_url(const char *url);

typedef struct ps_app_update_identity {
    char version[21];
    char commit[41];
    char binary_sha256[65];
    const char *isa;
    const char *tier;
} ps_app_update_identity;

bool ps_app_update_identity_parse(const char *info, size_t length, const char *isa,
                                  const char *build_tier, ps_app_update_identity *out);
/* True when a digest is available. The commit is empty for an unverified identity. */
bool ps_app_update_identity_read(const char *isa, const char *build_tier,
                                 ps_app_update_identity *out);
/* True when valid disk metadata differs from the running executable. */
bool ps_app_update_identity_restart_required(const char *isa, const char *build_tier);
bool ps_app_update_identity_matches(const ps_app_update_identity *identity, const char *hash_output,
                                    size_t length);

#endif
