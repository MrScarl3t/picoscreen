/*
 * Purpose: Declares the Print screen sub-pages for files, queue, and history.
 * Ownership: Creates widgets under the caller's parent; tab state is module-static.
 * Threading: Single UI thread only.
 * Lifetime: Widgets belong to the LVGL tree; tab state survives rebuilds.
 * Related: ui/screens/ps_print.c, ui/ps_ui_util.h, core/ps_files.h
 */
#ifndef PS_PRINT_SCREENS_H
#define PS_PRINT_SCREENS_H

#include "ui/ps_ui.h"

lv_obj_t *ps_print_files_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_print_queue_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_print_history_page(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_PRINT_SCREENS_H */
