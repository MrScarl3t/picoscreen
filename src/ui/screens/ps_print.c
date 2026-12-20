/*
 * Purpose: Composes Print: idle header with tabs/controls, files/queue/USB body, active view.
 * Ownership: Creates widgets under the shell content parent; tab/filter state is static.
 * Threading: Single UI thread only.
 * Lifetime: Widgets are LVGL-owned; the search dialog closes with its layer.
 * Related: ui/screens/ps_print_files.c, ui/screens/ps_print_active.c
 */
#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_print_usb.h"

static lv_obj_t *usb_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    (void)ps_print_header(root, ctx);
    (void)ps_print_usb_page(root, ctx);
    return root;
}

lv_obj_t *ps_screen_print(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    ps_print_state state = ctx->model->snap.state;
    bool active = state == PS_PRINT_PRINTING || state == PS_PRINT_PAUSED;
    if (active)
        return ps_print_active_view(parent, ctx);
    if (ps_print_tab() == PS_PRINT_TAB_USB)
        return usb_page(parent, ctx);
    return ps_print_files_page(parent, ctx);
}
