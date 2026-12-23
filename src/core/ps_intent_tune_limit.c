/*
 * Purpose: Builds and bounds live printer tuning intents.
 * Ownership: Returns values owned by the caller.
 * Threading: Pure functions with no shared state.
 * Lifetime: No allocation; arguments are borrowed for each call.
 * Related: core/ps_intent.h, core/ps_intent_validate_bounds.c.
 */
#include "core/ps_intent.h"

ps_command_intent ps_intent_tune_limit(ps_tune_limit kind, float value) {
    ps_command_intent intent = ps_intent_make(PS_INTENT_TUNE_LIMIT);
    intent.data.tune_limit.kind = kind;
    intent.data.tune_limit.value = value;
    return intent;
}

bool ps_intent_tune_limit_bounds(ps_tune_limit kind, float *lo, float *hi) {
    if (!lo || !hi)
        return false;
    switch (kind) {
    case PS_TUNE_PRESSURE_ADVANCE:
        *lo = 0.0f;
        *hi = 2.0f;
        return true;
    case PS_TUNE_ACCELERATION:
        *lo = 100.0f;
        *hi = 20000.0f;
        return true;
    case PS_TUNE_VELOCITY:
        *lo = 10.0f;
        *hi = 1000.0f;
        return true;
    default:
        return false;
    }
}
