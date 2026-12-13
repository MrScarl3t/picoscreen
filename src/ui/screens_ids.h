/*
 * Purpose: Screen ids in registry order, usable as ps_ui_show_screen() indices.
 * Ownership: Compile-time enum only; no runtime state.
 * Threading: Pure constants.
 * Lifetime: N/A.
 * Related: ui/screens.def, ui/ps_ui.h, ui/ps_shell.c
 */
#ifndef PS_SCREENS_IDS_H
#define PS_SCREENS_IDS_H

#include "ps_build_config.h"

/* Values equal the factory/nav order in screens.def, so they can be passed
 * directly to ps_ui_show_screen(). Keep screens.def as the single source. */
typedef enum ps_screen_id {
#define X(id, icon, title, symbol, guard, tier) PS_SCREEN_ID_##id,
#include "ui/screens.def"
#undef X
    PS_SCREEN_ID_COUNT
} ps_screen_id;

#endif /* PS_SCREENS_IDS_H */
