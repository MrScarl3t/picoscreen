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
