/*
 * Purpose: Declares the Print screen sub-pages (files, queue, USB) and idle header state.
 * Ownership: Creates widgets under the caller's parent; header/tab state is module-static.
 * Threading: Single UI thread only.
 * Lifetime: Widgets belong to the LVGL tree; tab/filter state survives rebuilds.
 * Related: ui/screens/ps_print.c, ps_print_files.c, ps_print_usb.c, ui/ps_ui_util.h
 */
#ifndef PS_PRINT_SCREENS_H
#define PS_PRINT_SCREENS_H

#include "core/ps_files.h"
#include "ui/ps_ui.h"
#include "ui/screens/ps_print_layout.h"

enum { PS_PRINT_TAB_FILES = 0, PS_PRINT_TAB_QUEUE = 1, PS_PRINT_TAB_USB = 2 };

/* Single-row idle header: tabs, sort, search, and queue actions. */
lv_obj_t *ps_print_header(lv_obj_t *parent, const ps_ui_ctx *ctx);
int ps_print_tab(void);
void ps_print_show_tab(int32_t tab);
/* Persisted layout setting clamped to 0..3 (auto/list/2x2/4x2). */
int ps_print_layout_mode(void);
/* Resolved grid for the current model and default display dimensions. */
ps_print_grid ps_print_current_grid(void);
ps_file_sort ps_print_sort(void);
const char *ps_print_query(void);
void ps_print_set_query(const char *query);

lv_obj_t *ps_print_files_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_print_queue_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_print_history_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
/* Queue list stacked over history for the combined Print tab. */
lv_obj_t *ps_print_queue_history_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_print_active_view(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_PRINT_SCREENS_H */
