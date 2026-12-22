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
typedef struct spool_pick_capture {
    int calls;
    uint32_t id;
    char name[PS_SPOOL_NAME_MAX];
} spool_pick_capture;

static void spool_pick_test_cb(const ps_spool *spool, void *user) {
    spool_pick_capture *capture = user;
    if (!capture)
        return;
    capture->calls++;
    capture->id = spool ? spool->id : 0;
    snprintf(capture->name, sizeof(capture->name), "%s", spool ? spool->name : "");
}

void check_m21_spools_pick(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model offline;
    ps_ui_model empty;
    spool_pick_capture capture = {0};
    lv_obj_t *layer;
    lv_obj_t *title;
    lv_obj_t *row;
    lv_obj_t *swatch;

    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.spools.enabled = true;
    model.spools.available = true;
    PS_CHECK(model.spools.spool_count >= 2);
    if (model.spools.spool_count >= 2) {
        model.spools.spools[1].remaining_g = 0.0f;
        model.spools.spools[1].remaining_pct = 42.0f;
    }
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spools_pick_open(layer, ps_ui_ctx_get(), spool_pick_test_cb, &capture);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Quick-Pick from Spoolman", false) != NULL);
    title = test_ui_find_label_text(layer, "#1 Galaxy Black", false);
    PS_CHECK(title != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "742 g", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "42%", false) != NULL);
    row = title ? lv_obj_get_parent(title) : NULL;
    PS_CHECK(row != NULL && lv_obj_get_child_count(row) >= 4);
    swatch = row ? lv_obj_get_child(row, 0) : NULL;
    PS_CHECK(swatch != NULL);
    if (swatch) {
        PS_CHECK(lv_obj_get_width(swatch) == 20 && lv_obj_get_height(swatch) == 20);
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(swatch, LV_PART_MAIN),
                             lv_color_make(0x1C, 0x1C, 0x1E)));
    }
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-spools-pick", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    if (row)
        lv_obj_send_event(row, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.id == 1);
    PS_CHECK(strcmp(capture.name, "Galaxy Black") == 0);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    offline = model;
    offline.spools.available = false;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &offline);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spools_pick_open(layer, ps_ui_ctx_get(), spool_pick_test_cb, &capture);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Spoolman offline", false) != NULL);
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    empty = offline;
    empty.spools.enabled = true;
    empty.spools.available = true;
    empty.spools.spool_count = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &empty);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spools_pick_open(layer, ps_ui_ctx_get(), spool_pick_test_cb, &capture);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "No spools in Spoolman", false) != NULL);
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_clean(lv_layer_top());
}

static void check_material_quick_pick(const char *material) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.toolheads = 1;
    model.spools.lane_count = 0;
    model.spools.enabled = true;
    model.spools.available = true;
    model.spools.spool_count = 2;
    snprintf(model.spools.spools[1].material, sizeof(model.spools.spools[1].material), "%s",
             material);
    snprintf(model.spools.spools[1].name, sizeof(model.spools.spools[1].name), "%s", "Pick test");
    model.spools.spools[1].id = 2;
    model.spools.active_id = 1;
    ps_spools_host_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    ps_spools_host_reset();
    ps_spools_host_sync(&model.spools, model.toolheads, false);
    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spool_editor_open_slot(layer, ps_ui_ctx_get(), 0);
    lv_obj_update_layout(layer);
    static const char *const common[] = {"PLA", "PETG", "ABS", "ASA", "TPU", "More"};
    for (size_t i = 0; i < sizeof(common) / sizeof(common[0]); i++) {
        lv_obj_t *label = test_ui_find_label_text(layer, common[i], false);
        PS_CHECK(label != NULL);
        if (label) {
            lv_area_t bounds;
            lv_obj_get_coords(lv_obj_get_parent(label), &bounds);
            PS_CHECK(bounds.x1 >= 0 &&
                     bounds.x2 < lv_display_get_horizontal_resolution(lv_display_get_default()));
        }
    }
    lv_obj_t *more = test_ui_find_label_text(layer, "More", false);
    lv_obj_t *extended = test_ui_find_label_text(layer, "PC", false);
    PS_CHECK(more && extended);
    if (extended)
        PS_CHECK(lv_obj_is_hidden(lv_obj_get_parent(extended)));
    test_ui_click_label_button(layer, "More");
    lv_obj_update_layout(layer);
    if (extended)
        PS_CHECK(!lv_obj_is_hidden(lv_obj_get_parent(extended)));
    test_ui_click_label_button(layer, "PC");
    PS_CHECK(test_ui_find_label_text(layer, "PC •", true) != NULL);
    test_ui_click_label_button(layer, "Custom");
    lv_obj_update_layout(layer);
    lv_obj_t *custom_title = test_ui_find_label_text(layer, "Custom material", false);
    PS_CHECK(custom_title != NULL);
    lv_obj_t *custom_dialog = custom_title ? lv_obj_get_parent(custom_title) : NULL;
    while (custom_dialog && lv_obj_get_parent(custom_dialog) != layer)
        custom_dialog = lv_obj_get_parent(custom_dialog);
    lv_obj_t *custom_input = custom_dialog ? test_ui_find_textarea(custom_dialog) : NULL;
    PS_CHECK(custom_input != NULL);
    if (custom_input)
        lv_textarea_set_text(custom_input, "Custom blend");
    if (custom_dialog)
        test_ui_click_label_button(custom_dialog, "Done");
    PS_CHECK(test_ui_find_label_text(layer, "Custom blend •", true) != NULL);
    test_ui_click_label_button(layer, "Save");
    const ps_spool_host_slot *slot = ps_spools_host_at(0);
    PS_CHECK(slot && strcmp(slot->material, "Custom blend") == 0);
    ps_spool_editor_open_slot(layer, ps_ui_ctx_get(), 0);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Custom blend •", true) != NULL);
    test_ui_click_label_button(layer, "Spoolman Pick");
    lv_obj_update_layout(layer);
    lv_obj_t *title = test_ui_find_label_text(layer, "#2 Pick test", false);
    PS_CHECK(title != NULL);
    if (title)
        lv_obj_send_event(lv_obj_get_parent(title), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, material, true) != NULL);
    test_ui_click_label_button(layer, "Save");
    slot = ps_spools_host_at(0);
    PS_CHECK(slot && strcmp(slot->material, material) == 0);
    ps_spool_editor_open_slot(layer, ps_ui_ctx_get(), 0);
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, material, true) != NULL);
    test_ui_click_label_button(layer, "Save");
    slot = ps_spools_host_at(0);
    PS_CHECK(slot && strcmp(slot->material, material) == 0);
    lv_obj_clean(lv_layer_top());
    ps_spools_host_reset();
}

void check_task4_materials(int32_t w, int32_t h) {
    (void)w;
    (void)h;
    check_material_quick_pick("PC");
    check_material_quick_pick("Mystery blend");
}

#endif
