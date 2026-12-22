/*
 * Purpose: Headless smoke test rendering every view at all five breakpoints.
 * Ownership: Test owns the display and framebuffer; no files are written.
 * Threading: Single-threaded; LVGL initialised once.
 * Lifetime: Malloc per size, freed after each size.
 * Related: ui/ps_ui.h, sim/ps_mock.c, layout/ps_breakpoint.h
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#include "config/ps_policy.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"

#include "ps_mock.h"
#include "ps_test_util.h"
#include "test_ui_internal.h"
#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/ps_usb_banner.h"
#include "ui/screens/ps_calibration.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_guide_tour.h"
#include "ui/screens/ps_home_graph.h"
#include "ui/screens/ps_modal_camera.h"
#include "ui/screens/ps_modal_color.h"
#include "ui/screens/ps_modal_dryer.h"
#include "ui/screens/ps_modal_exclude.h"
#include "ui/screens/ps_modal_file.h"
#include "ui/screens/ps_modal_mmu_path.h"
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modal_temp_internal.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_badge.h"
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_spools_pick.h"
#include "ui/screens/ps_spools_remaining.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_wizard.h"
#include "ui/screens/ps_wizard_int.h"

#if PS_TIER_ID >= 3
void ps_spools_editor_color_grid(lv_obj_t *, uint32_t, void (*)(uint32_t, void *));

static int32_t center_x(lv_obj_t *obj) {
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    return a.x1 + a.x2;
}

void check_task5_color_grid(int32_t w, int32_t h) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_t *body = ps_ui_col(screen);
    lv_obj_set_size(body, w, h);
    ps_spools_editor_color_grid(body, 0, NULL);
    lv_obj_update_layout(screen);
    lv_obj_t *caption = test_ui_find_label_text(body, "FILAMENT", false);
    lv_obj_t *custom_label = test_ui_find_label_text(body, "Custom", false);
    PS_CHECK(caption && custom_label);
    if (!caption || !custom_label)
        return;
    lv_obj_t *custom = lv_obj_get_parent(custom_label);
    PS_CHECK(abs(center_x(caption) - center_x(custom)) <= 2);
    PS_CHECK(abs(center_x(custom_label) - center_x(custom)) <= 2);
    lv_area_t caption_bounds, custom_bounds;
    lv_obj_get_coords(caption, &caption_bounds);
    lv_obj_get_coords(custom, &custom_bounds);
    PS_CHECK(custom_bounds.y1 > caption_bounds.y2);
    lv_obj_t *filament = lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(caption)));
    lv_obj_t *grid = lv_obj_get_child(filament, 1);
    uint32_t rows = lv_obj_get_child_count(grid), count = 0;
    PS_CHECK(rows > 0);
    for (uint32_t r = 0; r < rows; r++) {
        lv_obj_t *row = lv_obj_get_child(grid, (int32_t)r);
        uint32_t n = lv_obj_get_child_count(row);
        PS_CHECK(n > 0 && n <= 7);
        if (r + 1 < rows)
            PS_CHECK(n == 7);
        lv_obj_t *first = lv_obj_get_child(row, 0);
        lv_obj_t *last = lv_obj_get_child(row, (int32_t)n - 1);
        lv_area_t a, b, bounds;
        lv_obj_get_coords(first, &a);
        if (r == 0) {
            PS_CHECK(abs((caption_bounds.y1 + caption_bounds.y2) - (a.y1 + a.y2)) <= 2);
        }
        lv_obj_get_coords(last, &b);
        lv_obj_get_coords(grid, &bounds);
        PS_CHECK(abs((a.x1 + b.x2) - (bounds.x1 + bounds.x2)) <= 2);
        PS_CHECK(a.x1 >= bounds.x1 && b.x2 <= bounds.x2);
        for (uint32_t i = 0; i < n; i++) {
            lv_obj_t *button = lv_obj_get_child(row, (int32_t)i);
            lv_obj_t *swatch = lv_obj_get_child(button, 1);
            PS_CHECK(swatch != NULL);
            if (swatch) {
                lv_area_t button_bounds, swatch_bounds;
                lv_obj_get_coords(button, &button_bounds);
                lv_obj_get_coords(swatch, &swatch_bounds);
                PS_CHECK(abs(center_x(swatch) - center_x(button)) <= 2);
                PS_CHECK(abs((swatch_bounds.y1 + swatch_bounds.y2) -
                             (button_bounds.y1 + button_bounds.y2)) <= 2);
                PS_CHECK(button_bounds.x1 >= 0 && button_bounds.x2 < w);
                PS_CHECK(button_bounds.y1 >= 0 && button_bounds.y2 < h);
            }
        }
        count += n;
    }
    PS_CHECK(count == 13);
    PS_CHECK(lv_obj_get_child_count(lv_obj_get_child(grid, (int32_t)rows - 1)) ==
             (count - 1) % 7 + 1);
    lv_obj_delete(body);
}

static void check_empty_inventory_after_loaded_lanes(void) {
    ps_spools spools = {.lane_count = 1, .lanes = {{.present = true, .material = "PLA"}}};

    ps_spools_host_reset();
    ps_spools_host_sync(&spools, 1, false);
    PS_CHECK(ps_spools_host_count() == 1);
    ps_spools_host_sync(&spools, 1, true);
    PS_CHECK(ps_spools_host_count() == 0);
    ps_spools_host_sync(&spools, 1, false);
    PS_CHECK(ps_spools_host_count() == 1);
    ps_spools_host_reset();
}

static void check_direct_tool_slot(void) {
    ps_spools spools = {.spool_count = 2, .active_id = 2, .spools = {{.id = 1}, {.id = 2}}};
    ps_spools_host_sync(&spools, 1, false);
    PS_CHECK(ps_spools_host_count() == 1);
    const ps_spool_host_slot *slot = ps_spools_host_at(0);
    PS_CHECK(slot && slot->tool == 0 && slot->source_spool_id == 2 && slot->active);
    ps_spools_host_sync(&spools, 1, true);
    PS_CHECK(ps_spools_host_count() == 2);
    spools.active_id = 0;
    ps_spools_host_sync(&spools, 1, false);
    slot = ps_spools_host_at(0);
    PS_CHECK(ps_spools_host_count() == 1 && slot && !slot->present);
    ps_spools_host_reset();
}

void check_m21_spools_remaining(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_spool_host_slot slot;
    ps_spool spool;
    float grams = -1.0f;
    float total = -1.0f;
    float g_per_m;
    lv_obj_t *layer;
    lv_obj_t *caption;
    lv_obj_t *row;
    lv_obj_t *minus;
    lv_obj_t *plus;
    lv_obj_t *g_button;
    lv_obj_t *m_button;
    lv_obj_t *input;

    check_empty_inventory_after_loaded_lanes();
    check_direct_tool_slot();
    g_per_m = ps_spools_remaining_grams_per_m("PLA");
    PS_CHECK(float_near(g_per_m, 100.0f * 0.0240528f * 1.24f, 0.001f));
    PS_CHECK(float_near(g_per_m, 2.9825f, 0.01f));
    PS_CHECK(float_near(ps_spools_remaining_grams_per_m(NULL), g_per_m, 0.001f));

    memset(&slot, 0, sizeof(slot));
    memset(&spool, 0, sizeof(spool));
    slot.total_g = 1000.0f;
    spool.remaining_g = 742.0f;
    spool.remaining_pct = 74.2f;
    ps_spools_remaining_derive(&slot, &spool, &grams, &total);
    PS_CHECK(float_near(grams, 742.0f, 0.01f));
    PS_CHECK(float_near(total, 1000.0f, 0.1f));
    spool.remaining_g = 0.0f;
    spool.remaining_pct = 35.0f;
    ps_spools_remaining_derive(&slot, &spool, &grams, &total);
    PS_CHECK(float_near(grams, 350.0f, 0.01f));
    PS_CHECK(float_near(total, 1000.0f, 0.01f));

    ps_spools_remaining_set_values(742.0f, 1000.0f);
    PS_CHECK(ps_spools_remaining_pct() == 74);
    ps_spools_remaining_set_values(2000.0f, 1000.0f);
    PS_CHECK(ps_spools_remaining_pct() == 100);
    ps_spools_remaining_set_values(-5.0f, 1000.0f);
    PS_CHECK(ps_spools_remaining_pct() == 0);
    ps_spools_remaining_set_values(500.0f, 0.0f);
    PS_CHECK(ps_spools_remaining_total_g() > 999.0f);
    PS_CHECK(ps_spools_remaining_pct() == 50);

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.toolheads = 1;
    model.spools.lane_count = 0;
    model.spools.enabled = true;
    model.spools.available = true;
    model.spools.spool_count = 1;
    memset(&model.spools.spools[0], 0, sizeof(model.spools.spools[0]));
    model.spools.spools[0].id = 1;
    snprintf(model.spools.spools[0].name, sizeof(model.spools.spools[0].name), "%s", "Test PLA");
    snprintf(model.spools.spools[0].material, sizeof(model.spools.spools[0].material), "%s", "PLA");
    model.spools.spools[0].color_rgb = 0x1E88E5u;
    model.spools.spools[0].remaining_g = 742.0f;
    model.spools.spools[0].remaining_pct = 74.2f;
    model.spools.active_id = 1;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    ps_spools_host_reset();
    ps_spools_host_sync(&model.spools, model.toolheads, true);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spool_editor_open_slot(layer, ps_ui_ctx_get(), 0);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Spool editor", false) != NULL);

    caption = test_ui_find_label_text(layer, "REMAINING", false);
    PS_CHECK(caption != NULL);
    row = caption ? lv_obj_get_parent(caption) : NULL;
    PS_CHECK(row != NULL);
    minus = test_ui_find_label_text(row, "-", false);
    plus = test_ui_find_label_text(row, "+", false);
    g_button = test_ui_find_label_text(row, "g", false);
    m_button = test_ui_find_label_text(row, "m", false);
    input = test_ui_find_textarea(row);
    PS_CHECK(minus != NULL && plus != NULL);
    PS_CHECK(g_button != NULL && m_button != NULL);
    PS_CHECK(input != NULL);
    if (!row || !minus || !plus || !g_button || !m_button || !input)
        return;
    PS_CHECK(strcmp(lv_textarea_get_text(input), "742") == 0);
    PS_CHECK(lv_obj_get_scrollbar_mode(input) == LV_SCROLLBAR_MODE_OFF);
    PS_CHECK(lv_obj_is_scrollable(input));
    lv_obj_send_event(input, LV_EVENT_FOCUSED, NULL);
    lv_textarea_set_text(input, "123456");
    lv_textarea_add_char(input, '7');
    PS_CHECK(strcmp(lv_textarea_get_text(input), "1234567") == 0);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 100000.0f, 0.01f));
    lv_obj_update_layout(layer);
    lv_obj_scroll_to_view_recursive(input, LV_ANIM_OFF);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-spools-remaining-editable", w, h);
    ps_spools_remaining_set_values(742.0f, 1000.0f);

    lv_obj_send_event(lv_obj_get_parent(plus), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 752.0f, 0.01f));
    PS_CHECK(strcmp(lv_textarea_get_text(input), "752") == 0);
    lv_obj_send_event(lv_obj_get_parent(minus), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 742.0f, 0.01f));
    PS_CHECK(strcmp(lv_textarea_get_text(input), "742") == 0);

    lv_obj_send_event(lv_obj_get_parent(m_button), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 742.0f, 0.01f));
    PS_CHECK(lv_obj_has_state(lv_obj_get_parent(m_button), LV_STATE_CHECKED));
    PS_CHECK(strcmp(lv_textarea_get_text(input), "742") != 0);
    PS_CHECK(float_near(strtof(lv_textarea_get_text(input), NULL), 742.0f / g_per_m, 0.11f));
    lv_obj_send_event(lv_obj_get_parent(plus), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 742.0f + g_per_m, 0.01f));
    PS_CHECK(float_near(strtof(lv_textarea_get_text(input), NULL), 742.0f / g_per_m + 1.0f, 0.11f));
    lv_obj_send_event(lv_obj_get_parent(minus), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 742.0f, 0.01f));

    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-spools-remaining", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
    ps_spools_host_reset();
}

#endif
