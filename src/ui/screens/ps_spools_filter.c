/*
 * Purpose: Implements horizontal filter pills for multi-tool Spools slot filtering.
 * Ownership: Module owns static selection; row widgets belong to the caller's tree.
 * Thread/reentrancy: Single UI thread only; click callbacks refresh the active screen.
 * Allocation/lifetime: No heap; bounded static selection and strip objects.
 * Related: ps_spools_filter.h, ui/screens/ps_spools.c, libs/m3e/m3e_button.h
 */
#include "ui/screens/ps_spools_filter.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

static int32_t s_selected = -1;

static void filter_pressed(lv_event_t *e) {
    uintptr_t code = (uintptr_t)lv_event_get_user_data(e);
    s_selected = code == 0 ? -1 : (int32_t)(code - 1);
    ps_ui_refresh_screen();
}

int32_t ps_spools_filter_selected(void) {
    return s_selected;
}

void ps_spools_filter_reset(void) {
    s_selected = -1;
}

void ps_spools_filter_build(lv_obj_t *parent, uint8_t total, uint8_t tools) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, 30);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, 1);
    lv_obj_set_scrollable(row, true);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    char label[20];
    snprintf(label, sizeof(label), "All (%u)", (unsigned)total);
    for (uint32_t code = 0; code <= tools; code++) {
        const char *text = label;
        if (code > 0) {
            snprintf(label, sizeof(label), "T%u", (unsigned)(code - 1));
            text = label;
        }
        bool selected = code == 0 ? s_selected < 0 : s_selected == (int32_t)(code - 1);
        lv_obj_t *pill =
            m3e_button_create(row, text, selected ? M3E_BUTTON_TONAL : M3E_BUTTON_TEXT);
        lv_obj_set_height(pill, 28);
        ps_ui_text_font(lv_obj_get_child(pill, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(pill, 10);
        m3e_button_set_checked(pill, selected);
        lv_obj_add_event_cb(pill, filter_pressed, LV_EVENT_CLICKED, (void *)(uintptr_t)code);
    }
}
