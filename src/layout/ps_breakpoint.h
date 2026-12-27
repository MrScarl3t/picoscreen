/*
 * Purpose: Resolves physical logical dimensions to a UI breakpoint class.
 * Ownership: Pure helper; no state.
 * Threading: Reentrant and allocation-free.
 * Lifetime: Returned names are static string literals.
 * Related: ui/ps_shell.c, layout/ps_layout.c
 */
#ifndef PS_BREAKPOINT_H
#define PS_BREAKPOINT_H

#include <stdbool.h>
#include <stdint.h>

typedef enum ps_breakpoint {
    PS_BP_TINY = 0,
    PS_BP_COMPACT,
    PS_BP_LANDSCAPE,
    PS_BP_PORTRAIT,
    PS_BP_SQUARE,
    PS_BP_LARGE
} ps_breakpoint;

ps_breakpoint ps_breakpoint_resolve(int32_t width, int32_t height);
/* Use a caller's width class for the compact-width fallback. */
ps_breakpoint ps_breakpoint_resolve_with_compact_width(int32_t width, int32_t height,
                                                       bool compact_width);
const char *ps_breakpoint_name(ps_breakpoint bp);

/* Portrait/square layouts use a bottom navigation bar instead of a rail. */
bool ps_breakpoint_bottom_nav(ps_breakpoint bp);

/* Compact metrics: 480x320 and 532x300 need tighter spacing and type. */
bool ps_breakpoint_compact(ps_breakpoint bp);

#endif /* PS_BREAKPOINT_H */
