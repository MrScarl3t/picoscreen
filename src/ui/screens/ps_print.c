/*
 * Purpose: Composes Print: file library when idle, live job view when printing.
 * Ownership: Creates widgets under the shell content parent.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; progress/labels bind to global subjects.
 * Related: ui/screens/ps_print_files.c, ui/screens/ps_print_active.c
 */
#include "ui/ps_ui.h"
#include "ui/screens/ps_print_screens.h"

lv_obj_t *ps_screen_print(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_print_state state = ctx->model->snap.state;
    bool active = state == PS_PRINT_PRINTING || state == PS_PRINT_PAUSED;
    return active ? ps_print_active_view(parent, ctx) : ps_print_files_page(parent, ctx);
}
