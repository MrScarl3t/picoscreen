/*
 * Purpose: Implements exact-dimension breakpoint matching plus orientation fallbacks.
 * Ownership: Stateless.
 * Threading: Reentrant, no globals written.
 * Lifetime: Static name table only.
 * Related: layout/ps_breakpoint.h
 */
#include "layout/ps_breakpoint.h"

ps_breakpoint ps_breakpoint_resolve(int32_t width, int32_t height) {
    return ps_breakpoint_resolve_with_compact_width(width, height, width <= 600);
}

ps_breakpoint ps_breakpoint_resolve_with_compact_width(int32_t width, int32_t height,
                                                       bool compact_width) {
    if (width <= 0 || height <= 0)
        return PS_BP_TINY;
    if (width <= 360)
        return PS_BP_TINY;
    if (width == 532 && height == 300)
        return PS_BP_COMPACT;
    if (width == 480 && height == 320)
        return PS_BP_COMPACT;
    if (width == 800 && height == 480)
        return PS_BP_LANDSCAPE;
    if (width == 480 && height == 800)
        return PS_BP_PORTRAIT;
    if (width == 720 && height == 720)
        return PS_BP_SQUARE;
    if (width >= 1000 && height >= 560)
        return PS_BP_LARGE;
    if (height > width + 40)
        return PS_BP_PORTRAIT;
    if (width - height < 40)
        return PS_BP_SQUARE;
    if (compact_width || height <= 340)
        return PS_BP_COMPACT;
    return PS_BP_LANDSCAPE;
}

const char *ps_breakpoint_name(ps_breakpoint bp) {
    switch (bp) {
    case PS_BP_TINY:
        return "tiny";
    case PS_BP_COMPACT:
        return "compact";
    case PS_BP_LANDSCAPE:
        return "landscape";
    case PS_BP_PORTRAIT:
        return "portrait";
    case PS_BP_SQUARE:
        return "square";
    case PS_BP_LARGE:
        return "large";
    }
    return "unknown";
}

bool ps_breakpoint_bottom_nav(ps_breakpoint bp) {
    return bp == PS_BP_PORTRAIT;
}

bool ps_breakpoint_compact(ps_breakpoint bp) {
    return bp == PS_BP_COMPACT || bp == PS_BP_TINY;
}
