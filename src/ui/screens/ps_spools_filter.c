/*
 * Purpose: Implements horizontal filter pills for multi-tool Spools slot filtering.
 * Ownership: Module owns static selection; row widgets belong to the caller's tree.
 * Thread/reentrancy: Single UI thread only; click callbacks refresh the active screen.
 * Allocation/lifetime: No heap; bounded static selection and strip objects.
 * Related: ps_spools_filter.h, ui/screens/ps_spools.c, libs/m3e/ps_ui_m3_button.h
 */
#include "ui/screens/ps_spools_filter.h"

#include <stdio.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

static void filter_pressed(lv_event_t *e) {
    uintptr_t code = (uintptr_t)lv_event_get_user_data(e);
    ps_spools_filter_select(code == 0 ? -1 : (int32_t)(code - 1));
    ps_ui_refresh_screen();
}

void ps_spools_filter_build(lv_obj_t *parent, uint8_t total, uint8_t tools) {
    lv_obj_t *row = ps_ui_m3_filter_bar_create(parent);
    lv_obj_set_width(row, ps_ui_m3_scale_px(52 * (tools + 1)));
    ps_ui_pad(row, ps_ui_m3_scale_px(2), 0, ps_ui_m3_scale_px(2));
    char label[20];
    snprintf(label, sizeof(label), PS_UI_TR(spool_filter_all_format), (unsigned)total);
    for (uint32_t code = 0; code <= tools; code++) {
        const char *text = label;
        if (code > 0) {
            snprintf(label, sizeof(label), "T%u", (unsigned)(code - 1));
            text = label;
        }
        bool selected = code == 0 ? ps_spools_filter_selected() < 0
                                  : ps_spools_filter_selected() == (int32_t)(code - 1);
        lv_obj_t *pill = ps_ui_m3_filter_bar_add(row, text, selected, NULL, NULL);
        lv_obj_set_height(pill, ps_ui_m3_scale_px(26));
        ps_ui_pad(pill, ps_ui_m3_scale_px(2), 0, 0);
        ps_ui_text_font(lv_obj_get_child(pill, 0), &lv_font_montserrat_10);
        lv_obj_add_event_cb(pill, filter_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)code);
    }
}
