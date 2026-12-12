/*
 * Purpose: Parses and evaluates the safe `hw_guard` expression language (no eval).
 * Ownership: Caller owns ps_guard storage; parser fills a fixed token program.
 * Threading: Pure value functions; safe on separate instances.
 * Lifetime: No heap; strings are copied, counts bounded at compile time.
 * Related: layout/ps_layout.c, ui/widgets.def, core/ps_types.h
 */
#ifndef PS_HW_GUARD_H
#define PS_HW_GUARD_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_types.h"

#define PS_GUARD_MAX_OPS 32
#define PS_GUARD_MAX_STACK 16

typedef struct ps_guard_ctx {
    uint32_t caps;
    uint8_t toolheads;
    ps_firmware firmware;
} ps_guard_ctx;

typedef struct ps_guard {
    uint8_t ops[PS_GUARD_MAX_OPS];
    uint8_t args[PS_GUARD_MAX_OPS];
    uint8_t count;
    bool valid;
} ps_guard;

/* Compiles `text` into a postfix guard program. Returns false when malformed. */
bool ps_guard_parse(ps_guard *guard, const char *text);

/* Evaluates a parsed guard. Invalid programs fail closed (false). */
bool ps_guard_eval(const ps_guard *guard, const ps_guard_ctx *ctx);

/* Convenience: parse failure or eval false both return false. */
bool ps_guard_text_eval(const char *text, const ps_guard_ctx *ctx);

#endif /* PS_HW_GUARD_H */
