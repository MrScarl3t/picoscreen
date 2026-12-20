/*
 * Purpose: Internal state and parser/file-reader bridge for ps_policy modules.
 * Ownership: Caller owns ps_policy_state; helpers only fill it from bounded input.
 * Threading: Single startup thread; no locks or shared mutable scratch buffers.
 * Lifetime: Fixed arrays only; no heap and no file creation or writes.
 * Related: config/ps_policy.h, config/ps_policy.c, config/ps_policy_parse.c.
 */
#ifndef PS_POLICY_INTERNAL_H
#define PS_POLICY_INTERNAL_H

#include "config/ps_policy.h"

typedef struct ps_policy_state {
    bool flags[PS_POLICY_FLAG_COUNT];
    bool locked[PS_SET_COUNT];
    bool modules_locked[PS_MODULE_COUNT];
} ps_policy_state;

void ps_policy_state_defaults(ps_policy_state *state);
ps_setting_id ps_policy_resolve_token(const char *token);
ps_module_id ps_policy_resolve_module(const char *token);
ps_err_t ps_policy_parse_text(ps_policy_state *state, const char *text, size_t length);
ps_err_t ps_policy_read_file(const char *path, ps_policy_state *state, ps_policy_status *status);

#endif /* PS_POLICY_INTERNAL_H */
