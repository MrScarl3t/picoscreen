/*
 * Purpose: Exposes tier policy, motion policy, and target resource ceilings.
 * Ownership: The table is static; returned pointers must not be freed or mutated.
 * Threading: Read-only lookup is reentrant and thread-safe.
 * Lifetime: Returned table entries live for the process lifetime.
 * Related: cmake/ps_build_config.h.in, core/ps_snapshot.h.
 */
#ifndef PS_BUDGET_H
#define PS_BUDGET_H

#include <stdbool.h>
#include <stdint.h>

#include "ps_build_config.h"

#if !defined(PS_TIER_ID)
#error "PS_TIER_ID is not defined; configure with exactly one PS_TIER"
#endif

typedef enum ps_tier {
    PS_TIER_ULTRA_ECO = 1,
    PS_TIER_ECO = 2,
    PS_TIER_BALANCED = 3,
    PS_TIER_PRO = 4,
    PS_TIER_FULL = 5
} ps_tier_t;

typedef enum ps_motion_policy {
    PS_MOTION_OFF = 0,
    PS_MOTION_ESSENTIAL = 1,
    PS_MOTION_EXPRESSIVE = 2
} ps_motion_policy;

typedef struct ps_tier_budget {
    ps_tier_t tier;
    const char *name;
    ps_motion_policy motion;
    bool tls_allowed;
    uint32_t target_rss_kib; /* Inclusive benchmark median RSS ceiling. 0 disables the gate. */
    uint32_t measured_rss_kib;
} ps_tier_budget;

const ps_tier_budget *ps_tier_current(void);
const ps_tier_budget *ps_tier_lookup(ps_tier_t tier);
const ps_tier_budget *ps_tier_lookup_name(const char *name);
const char *ps_motion_policy_name(ps_motion_policy policy);
bool ps_tier_has_tls(void);

#endif
