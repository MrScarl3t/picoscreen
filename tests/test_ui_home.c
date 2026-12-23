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

static bool hcenter_near(lv_obj_t *obj, lv_obj_t *reference, int32_t tolerance_px) {
    lv_area_t a;
    lv_area_t b;
    int32_t diff;
    if (!obj || !reference)
        return false;
    lv_obj_get_coords(obj, &a);
    lv_obj_get_coords(reference, &b);
    diff = (a.x1 + a.x2) - (b.x1 + b.x2);
    if (diff < 0)
        diff = -diff;
    return diff <= tolerance_px * 2;
}

void check_home_alerts_tile_800x480(void) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *caption;
    lv_obj_t *body;
    lv_obj_t *value;
    lv_obj_t *sub;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.caps.flags &= ~PS_CAP_LIGHT;
    model.show_graph = true;
    model.alert_count = 0;
    model.alerts[0][0] = '\0';
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "Move / Home", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Preheat", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "MOVE", false) == NULL);
    caption = test_ui_find_label_text(content, "SYSTEM", false);
    PS_CHECK(caption != NULL);
    if (caption) {
        body = lv_obj_get_parent(caption);
        PS_CHECK(test_ui_find_label_text(body, "Settings", false) != NULL);
        lv_obj_send_event(lv_obj_get_parent(body), LV_EVENT_CLICKED, NULL);
        PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
        ps_ui_show_screen(PS_SCREEN_ID_home);
        lv_obj_update_layout(ps_shell_content());
        content = ps_shell_content();
    }

    caption = test_ui_find_label_text(content, "ALERTS", false);
    PS_CHECK(caption != NULL);
    body = caption ? lv_obj_get_parent(caption) : NULL;
    value = body ? test_ui_find_label_text(body, "OK", false) : NULL;
    sub = body ? test_ui_find_label_text(body, "No alerts", false) : NULL;
    PS_CHECK(value != NULL);
    PS_CHECK(sub != NULL);
    if (body && value && sub) {
        PS_CHECK(hcenter_near(value, body, 2));
        PS_CHECK(hcenter_near(sub, body, 2));
    }

    model.alert_count = 2;
    snprintf(model.alerts[0], sizeof(model.alerts[0]), "Nevermore Carbon filter due");
    snprintf(model.alerts[1], sizeof(model.alerts[1]), "Nozzle inspection due");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    caption = test_ui_find_label_text(content, "ALERTS", false);
    PS_CHECK(caption != NULL);
    body = caption ? lv_obj_get_parent(caption) : NULL;
    value = body ? test_ui_find_label_text(body, "2 Active", false) : NULL;
    const char *alert_subtitle = m3e_tokens_compact() ? "View alerts" : "Nevermore";
    sub = body ? test_ui_find_label_text(body, alert_subtitle, true) : NULL;
    PS_CHECK(value != NULL);
    PS_CHECK(sub != NULL);
    if (value)
        PS_CHECK(strcmp(lv_label_get_text(value), "2 Active") == 0);
    if (body && value && sub) {
        PS_CHECK(hcenter_near(value, body, 2));
        PS_CHECK(hcenter_near(sub, body, 2));
    }
    lv_obj_clean(lv_layer_top());
}

void check_m22_home_typography(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *title;
    lv_obj_t *cooldown;
    lv_point_t text_size = {0};
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.show_graph = true;
    snprintf(model.snap.filename, sizeof(model.snap.filename),
             "base+miffy+box_PLA_0.16mm_2h35m.gcode");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    title = test_ui_find_label_text(content, "base miffy box", false);
    PS_CHECK(title != NULL);
    PS_CHECK(test_ui_find_label_text(content, "base+miffy+box_PLA_0.16mm_2h35m.gcode", false) ==
             NULL);
    cooldown = test_ui_find_label_text(content, "COOLDOWN", false);
    PS_CHECK(cooldown != NULL);
    if (cooldown) {
        const lv_font_t *font = lv_obj_get_style_text_font(cooldown, LV_PART_MAIN);
        lv_text_get_size(&text_size, "COOLDOWN", font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        PS_CHECK(lv_obj_get_content_width(cooldown) >= text_size.x);
    }
    (void)w;
    (void)h;
    lv_obj_clean(lv_layer_top());
}
