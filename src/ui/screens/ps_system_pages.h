/*
 * Purpose: Declares the System hub sections, shared state, and all subpage builders.
 * Ownership: Caller owns the widget tree; section state is one file-static value.
 * Threading: Single UI thread only; no locks.
 * Lifetime: Enum/title strings are static; created widgets are LVGL-owned.
 * Related: ps_system.c, ps_system_pages.c, ps_system_recovery.c, ps_system_utility.c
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
    PS_SYS_RELIABILITY,
    PS_SYS_MAINTENANCE,
    PS_SYS_BACKUP,
    PS_SYS_GUIDE,
    PS_SYS_COUNT
} ps_system_section;

/* Grid state sentinel: PS_SYS_COUNT means the 4x2 hub grid is showing. */
ps_system_section ps_system_section_current(void);
void ps_system_section_set(ps_system_section section);
const char *ps_system_section_title(ps_system_section section);

/* Opens a System section from another screen (e.g. Spools -> AFC/MMU). */
void ps_system_open_section(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_system_section section);

/* Fills `parent` with the subpage content for `section` (header row is caller-owned). */
void ps_system_build_page(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_system_section section);

/* Dependency-free subpage builders driven by ps_system_build_page(). */
void ps_system_build_recovery_page(lv_obj_t *body, const ps_ui_ctx *ctx);
void ps_system_build_maintenance_page(lv_obj_t *body, const ps_ui_ctx *ctx);
void ps_system_build_backup_page(lv_obj_t *body, const ps_ui_ctx *ctx);
void ps_system_build_guide_page(lv_obj_t *body, const ps_ui_ctx *ctx);

/* Display/theme and network subpages live in ps_system_display.c. */
void ps_system_build_display_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_system_build_network_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_system_network_refresh(void);
void ps_system_network_reset(void);
/* Clamped model rotation (0/90/180/270), or 0 for unset/invalid values. */
int32_t ps_system_display_rotation(const ps_ui_model *model);

#endif /* PS_SYSTEM_PAGES_H */
