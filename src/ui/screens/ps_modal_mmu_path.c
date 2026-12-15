/*
 * Purpose: Compact filament path modal showing Prep, Hub, Tool, Buffer status honestly.
 * Ownership: Creates a modal subtree under parent; reads model values without retaining them.
 * Thread/reentrancy: Single UI thread only; no heap state and no network/sensor probing.
 * Allocation/lifetime: LVGL-owned widgets; absent sensors render as neutral unknown rows.
 * Related: ps_modal_mmu_path.h, ui/screens/ps_modals.h, libs/m3e/m3e_modal.h
 */
#include "ui/screens/ps_modal_mmu_path.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

static void close_path(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void path_row(lv_obj_t *parent, const char *section, const char *status) {
    lv_obj_t *row = ps_ui_flat_box(parent, 36, M3E_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 1, 0, 2);
    lv_obj_t *name = ps_ui_label(row, section, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(name, &lv_font_montserrat_12);
    lv_obj_t *chip =
        ps_ui_chip(row, status, M3E_ROLE_SURFACE_CONTAINER_HIGH, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(chip, &lv_font_montserrat_10);
}

void ps_modal_mmu_path_open(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent || !ctx || !ctx->model)
        return;
    const ps_ui_model *model = ctx->model;
    bool mmu = (model->caps.flags & PS_CAP_MMU) != 0;
    bool afc = (model->caps.flags & PS_CAP_AFC) != 0;
    lv_obj_t *dialog = ps_modal_open(parent, "Path status");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));

    char status[40];
    path_row(body, "Prep", "No sensor data");
    path_row(body, "Hub", mmu ? "MMU detected" : (afc ? "AFC detected" : "Unavailable"));

    uint8_t present_lanes = 0;
    for (uint8_t i = 0; i < model->spools.lane_count; i++) {
        if (model->spools.lanes[i].present || model->spools.lanes[i].material[0] != '\0')
            present_lanes++;
    }
    if (model->spools.lane_count > 0) {
        snprintf(status, sizeof(status), "%u lanes • %u present",
                 (unsigned)model->spools.lane_count, (unsigned)present_lanes);
    } else {
        uint8_t tools = model->toolheads ? model->toolheads : 1;
        snprintf(status, sizeof(status), "%u tool%s configured", (unsigned)tools,
                 tools == 1 ? "" : "s");
    }
    path_row(body, "Tool", status);
    path_row(body, "Buffer", "No sensor data");

    lv_obj_t *close = ps_modal_footer_button(dialog, "Close", M3E_BUTTON_FILLED);
    if (close) {
        lv_obj_set_ext_click_area(close, 8);
        lv_obj_add_event_cb(close, close_path, LV_EVENT_CLICKED, dialog);
    }
    ps_modal_finish(dialog);
}
