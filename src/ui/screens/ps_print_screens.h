/*
 * Purpose: Declares the Print screen sub-pages for files, queue, history, and active job.
 * Ownership: Creates widgets under the caller's parent; tab state is module-static.
 * Threading: Single UI thread only.
 * Lifetime: Widgets belong to the LVGL tree; tab state survives rebuilds.
 * Related: ui/screens/ps_print.c, ui/screens/ps_print_active.c, ui/ps_ui_util.h
 */
#ifndef PS_PRINT_SCREENS_H
#define PS_PRINT_SCREENS_H

#include "ui/ps_ui.h"

lv_obj_t *ps_print_files_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_print_queue_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_print_history_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
/* Queue list stacked over history for the combined Print tab. */
lv_obj_t *ps_print_queue_history_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_print_active_view(lv_obj_t *parent, const ps_ui_ctx *ctx);

#endif /* PS_PRINT_SCREENS_H */
