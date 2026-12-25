/*
 * Purpose: Builds the Spools toolbar dryer action pill gated on PS_CAP_DRYER.
 * Ownership: Creates one LVGL button under parent; no retained state.
 * Thread/reentrancy: Single UI thread only; callback opens modal on the UI layer.
 * Allocation/lifetime: Widget is LVGL-owned; returns NULL without capability.
 * Related: ps_spools_dryer.h, ps_modal_dryer.h, ui/ps_ui_util.h, libs/m3e/ps_ui_m3_button.h
 */
#include "ui/screens/ps_spools_dryer.h"

#include <stdio.h>

#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_dryer.h"
#include "ui/widgets/ps_ui_widgets.h"

static void dryer_pressed(lv_event_t *e) {
    (void)e;
    ps_modal_dryer_open(ps_ui_layer());
}

lv_obj_t *ps_spools_dryer_button(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!parent || !ctx || !ctx->model)
        return NULL;
    if ((ctx->model->caps.flags & PS_CAP_DRYER) == 0u)
        return NULL;
    bool drying = ps_modal_dryer_is_drying();
    char label[32];
    if (drying)
        snprintf(label, sizeof(label), PS_UI_TR(spool_dryer_button_format),
                 (int)ps_modal_dryer_temp_c());
    else
        snprintf(label, sizeof(label), "%s", PS_UI_TR(spool_dryer_label));
    lv_obj_t *btn = ps_ui_m3_button_create(
        parent, label, drying ? PS_UI_M3_BUTTON_TONAL : PS_UI_M3_BUTTON_STANDARD);
    ps_ui_dense(btn);
    lv_obj_set_height(btn, 32);
    lv_obj_set_ext_click_area(btn, 8);
    lv_obj_t *text = lv_obj_get_child(btn, 0);
    if (text)
        ps_ui_text_font(text, &lv_font_montserrat_10);
    lv_obj_add_event_cb(btn, dryer_pressed, LV_EVENT_CLICKED, NULL);
    return btn;
}
