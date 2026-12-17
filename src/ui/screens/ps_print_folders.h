/*
 * Purpose: Tracks the Print files folder, renders breadcrumbs, and derives child folders.
 * Ownership: Module owns the static current path and bounded folder list; widgets are caller-owned.
 * Threading: Single UI thread only; tap handlers refresh the active Print screen.
 * Lifetime: Current path and folder names persist across rebuilds; LVGL widgets tree-owned.
 * Related: ui/screens/ps_print_files.c, core/ps_files.h
 */
#ifndef PS_PRINT_FOLDERS_H
#define PS_PRINT_FOLDERS_H

#include <stdbool.h>
#include <stdint.h>

#include "ui/ps_ui.h"
#include "ui/screens/ps_print_layout.h"

/* Resets to root when the retained folder no longer exists in the file list. */
void ps_print_folders_sync(const ps_ui_model *m);
const char *ps_print_folder_current(void);
/* True when the file sits directly in the current folder (not a nested path). */
bool ps_print_folder_direct(const ps_ui_file *file);
/* Hidden at root; renders one compact scrollable back crumb inside subfolders. */
void ps_print_folder_breadcrumbs(lv_obj_t *parent);
/* Renders direct child folder tiles/rows matching query, grid, and tile geometry; returns count. */
uint8_t ps_print_folder_cards(lv_obj_t *parent, const ps_ui_model *m, const char *query,
                              const ps_print_grid *grid, const ps_print_geometry *geom);

#endif /* PS_PRINT_FOLDERS_H */
