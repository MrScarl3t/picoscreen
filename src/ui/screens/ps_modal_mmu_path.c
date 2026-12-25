/*
 * Purpose: Compact filament path modal showing Prep, Hub, Tool, Buffer status honestly.
 * Ownership: Creates a modal subtree under parent; reads model values without retaining them.
 * Thread/reentrancy: Single UI thread only; no heap state and no network/sensor probing.
 * Allocation/lifetime: LVGL-owned widgets; absent sensors render as neutral unknown rows.
 * Related: ps_modal_mmu_path.h, ui/screens/ps_modals.h, libs/m3e/ps_ui_m3_modal.h
 */
#include "ui/screens/ps_modal_mmu_path.h"

#include <stdio.h>

#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/widgets/ps_ui_widgets.h"

static void close_path(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void path_row(lv_obj_t *parent, const char *section, const char *status) {
    lv_obj_t *row = ps_ui_kv_row(parent, section, status);
    lv_obj_set_height(row, ps_ui_m3_scale_px(32));
}

void ps_modal_mmu_path_open(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || !ctx || !ctx->model)
        return;
    const ps_ui_model *model = ctx->model;
    bool mmu = (model->caps.flags & PS_CAP_MMU) != 0;
    bool afc = (model->caps.flags & PS_CAP_AFC) != 0;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(path_status_title));
    if (!dialog)
        return;
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));

    char status[40];
    path_row(body, PS_UI_TR(path_prep), PS_UI_TR(path_no_sensor_data));
    path_row(body, PS_UI_TR(path_hub),
             mmu ? PS_UI_TR(path_mmu_detected)
                 : (afc ? PS_UI_TR(path_afc_detected) : PS_UI_TR(unavailable)));

    uint8_t present_lanes = 0;
    for (uint8_t i = 0; i < model->spools.lane_count; i++) {
        if (model->spools.lanes[i].present || model->spools.lanes[i].material[0] != '\0')
            present_lanes++;
    }
    if (model->spools.lane_count > 0) {
        snprintf(status, sizeof(status), PS_UI_TR(path_lanes_present_format),
                 (unsigned)model->spools.lane_count, (unsigned)present_lanes);
    } else {
        uint8_t tools = model->toolheads ? model->toolheads : 1;
        snprintf(status, sizeof(status), PS_UI_TR(path_tools_configured_format), (unsigned)tools,
                 tools == 1 ? "" : "s");
    }
    path_row(body, PS_UI_TR(path_tool), status);
    path_row(body, PS_UI_TR(path_buffer), PS_UI_TR(path_no_sensor_data));

    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), PS_UI_M3_BUTTON_FILLED);
    if (close) {
        lv_obj_set_ext_click_area(close, 8);
        lv_obj_add_event_cb(close, close_path, LV_EVENT_CLICKED, dialog);
    }
    ps_modal_finish(dialog);
}
