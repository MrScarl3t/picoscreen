/*
 * Purpose: Declares the System hub sections and the subpage entry point.
 * Ownership: Caller owns the modal/subpage subtree created by the opener.
 * Threading: Single UI thread only.
 * Lifetime: Section enum is compile-time; created widgets are LVGL-owned.
 * Related: ui/screens/ps_system.c, ui/screens/ps_system_pages.c
 */
#ifndef PS_SYSTEM_PAGES_H
#define PS_SYSTEM_PAGES_H

#include "lvgl.h"

#include "ui/ps_ui.h"

typedef enum {
    PS_SYS_PRINTERS = 0,
    PS_SYS_NETWORK,
    PS_SYS_DISPLAY,
    PS_SYS_SAFETY,
    PS_SYS_MMU,
    PS_SYS_HEALTH,
    PS_SYS_UPDATES,
    PS_SYS_ABOUT,
    PS_SYS_COUNT
} ps_system_section;

/* Opens the interactive subpage for a hub tile under `parent` (usually the modal layer). */
void ps_system_open_section(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_system_section section);

/* Display/theme and network subpages live in ps_system_display.c. */
void ps_system_open_display_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_system_open_network_page(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_SYSTEM_PAGES_H */
