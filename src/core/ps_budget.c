#include "core/ps_budget.h"

#include <string.h>

/* Canonical motion defaults: ultra-eco/eco off, balanced essential, pro/full expressive. */
static const ps_tier_budget TIERS[] = {
    {PS_TIER_ULTRA_ECO, "ultra-eco", PS_MOTION_OFF, false, 3584u, 0u},
    {PS_TIER_ECO, "eco", PS_MOTION_OFF, false, 5120u, 0u},
    {PS_TIER_BALANCED, "balanced", PS_MOTION_ESSENTIAL, false, 10239u, 0u},
    {PS_TIER_PRO, "pro", PS_MOTION_EXPRESSIVE, true, 0u, 0u},
    {PS_TIER_FULL, "full", PS_MOTION_EXPRESSIVE, true, 0u, 0u},
};

const ps_tier_budget *ps_tier_current(void) {
    return ps_tier_lookup((ps_tier_t)PS_TIER_ID);
}

const ps_tier_budget *ps_tier_lookup(ps_tier_t tier) {
    size_t index;
    for (index = 0; index < sizeof(TIERS) / sizeof(TIERS[0]); index++) {
        if (TIERS[index].tier == tier) {
            return &TIERS[index];
        }
    }
    return NULL;
}

const ps_tier_budget *ps_tier_lookup_name(const char *name) {
    size_t index;
    if (name == NULL) {
        return NULL;
    }
    for (index = 0; index < sizeof(TIERS) / sizeof(TIERS[0]); index++) {
        if (strcmp(TIERS[index].name, name) == 0) {
            return &TIERS[index];
        }
    }
    return NULL;
}

const char *ps_motion_policy_name(ps_motion_policy policy) {
    switch (policy) {
    case PS_MOTION_OFF:
        return "off";
    case PS_MOTION_ESSENTIAL:
        return "essential";
    case PS_MOTION_EXPRESSIVE:
    default:
        return "expressive";
    }
}

bool ps_tier_has_tls(void) {
    const ps_tier_budget *tier = ps_tier_current();
    return tier != NULL && tier->tls_allowed;
}
