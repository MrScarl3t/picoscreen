/*
 * Purpose: Shares internal capability and parameter validation contracts.
 * Ownership: Reads caller-owned intents and context without mutating them.
 * Threading: Pure validation; no I/O or shared mutable state.
 * Lifetime: No allocation; input pointers are borrowed during each call.
 * Related: core/ps_intent_validate.c, core/ps_intent_validate_caps.c.
 */
#ifndef PS_INTENT_VALIDATE_INTERNAL_H
#define PS_INTENT_VALIDATE_INTERNAL_H

#include "core/ps_intent.h"

ps_err_t ps_intent_check_capabilities(const ps_command_intent *intent, const ps_capabilities *caps);
ps_err_t ps_intent_check_firmware(const ps_command_intent *intent, ps_firmware firmware);
ps_err_t ps_intent_check_levels(const ps_command_intent *intent);
ps_err_t ps_intent_check_new_bounds(const ps_command_intent *intent);

#endif /* PS_INTENT_VALIDATE_INTERNAL_H */
