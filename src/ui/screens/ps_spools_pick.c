/*
 * Purpose: Quick-Pick from Spoolman modal listing swatch, #id name, material, and grams.
 * Ownership: Creates one modal subtree under parent; no heap allocation.
 * Thread/reentrancy: Single UI thread only; selection closes modal before callback.
 * Allocation/lifetime: Widgets LVGL-owned; static dialog/callback state cleared on delete.
 * Related: ps_spools_pick.h, ps_spools_editor.c, ui/ps_ui_util.h, libs/m3e/ps_ui_m3_modal.h
 */
#include "ui/screens/ps_spools_pick.h"

#include <stdio.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/widgets/ps_ui_widgets.h"

static lv_obj_t *s_dialog;
static ps_spool_pick_cb s_cb;
static void *s_user;

static void dialog_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_dialog)
        return;
    s_dialog = NULL;
    s_cb = NULL;
    s_user = NULL;
}

static void close_pressed(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void weight_text(char *buf, size_t cap, const ps_spool *spool) {
    if (spool->remaining_g > 0.0f)
        snprintf(buf, cap, "%.0f g", (double)spool->remaining_g);
    else if (spool->remaining_pct >= 0.0f)
        snprintf(buf, cap, "%.0f%%", (double)spool->remaining_pct);
    else
        snprintf(buf, cap, "%.0f g", (double)spool->remaining_g);
}

static void pick_pressed(lv_event_t *e) {
    uint32_t id = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    const ps_spool *spool = ctx && ctx->model ? ps_spools_find(&ctx->model->spools, id) : NULL;
    if (!spool)
        return;
    lv_obj_t *dialog = s_dialog;
    ps_spool_pick_cb cb = s_cb;
    void *user = s_user;
    s_cb = NULL;
    s_user = NULL;
    if (dialog)
        ps_ui_m3_modal_close(dialog);
    if (cb)
        cb(spool, user);
}

static lv_obj_t *build_row(lv_obj_t *list, const ps_spool *spool) {
    char title[80];
    snprintf(title, sizeof(title), "#%u %s", (unsigned)spool->id,
             spool->name[0] ? spool->name : PS_UI_TR(spool_fallback));
    lv_obj_t *row = ps_ui_m3_button_create(list, title, PS_UI_M3_BUTTON_STANDARD);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, 48);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 1, 0, 2);
    lv_obj_add_event_cb(row, pick_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)spool->id);
    lv_obj_t *swatch = ps_ui_color_swatch(row, spool->color_rgb, 20);
    lv_obj_move_to_index(swatch, 0);
    lv_obj_t *name = lv_obj_get_child(row, 1);
    if (name) {
        ps_ui_text_font(name, &lv_font_montserrat_10);
        ps_ui_single_line(name);
        lv_obj_set_flex_grow(name, 1);
        lv_obj_set_width(name, 0);
    }
    const char *material = spool->material[0] ? spool->material : PS_UI_TR(unknown);
    lv_obj_t *mat =
        ps_ui_label(row, material, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(mat, &lv_font_montserrat_10);
    char grams[24];
    weight_text(grams, sizeof(grams), spool);
    lv_obj_t *amount =
        ps_ui_label(row, grams, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(amount, &lv_font_montserrat_10);
    return row;
}

void ps_spools_pick_open(lv_obj_t *parent, const ps_ui_ctx *ctx, ps_spool_pick_cb cb, void *user) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || !ctx || !ctx->model || s_dialog)
        return;
    const ps_ui_model *model = ctx->model;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(spool_quick_pick_title));
    if (!dialog)
        return;
    s_dialog = dialog;
    s_cb = cb;
    s_user = user;
    lv_obj_add_event_cb(dialog, dialog_deleted, LV_EVENT_DELETE, NULL);

    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    int32_t list_h = lv_obj_get_height(parent) - 150;
    if (list_h > 280)
        list_h = 280;
    if (list_h < 120)
        list_h = 120;
    lv_obj_set_height(body, list_h);
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(body, 0, 1, 1);

    if (!ps_spools_host_connected(&model->spools) || model->spools.spool_count == 0) {
        const char *text = ps_spools_host_connected(&model->spools)
                               ? PS_UI_TR(spool_no_spools_spoolman)
                               : PS_UI_TR(spoolman_offline);
        lv_obj_t *empty =
            ps_ui_label(body, text, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        ps_ui_text_font(empty, &lv_font_montserrat_10);
    } else {
        for (uint8_t i = 0; i < model->spools.spool_count && i < PS_SPOOL_MAX; i++)
            (void)build_row(body, &model->spools.spools[i]);
    }

    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    if (cancel) {
        lv_obj_set_ext_click_area(cancel, 8);
        lv_obj_add_event_cb(cancel, close_pressed, LV_EVENT_CLICKED, dialog);
    }
    ps_modal_finish(dialog);
}
