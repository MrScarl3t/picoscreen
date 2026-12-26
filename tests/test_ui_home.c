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
#include "ps_mock.h"
#include "ps_test_util.h"
#include "test_ui_internal.h"
#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_m3.h"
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
#include "ui/widgets/ps_ui_widgets.h"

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

static void check_colors_tile(void) {
    static const uint8_t counts[] = {0, 1, 2, 7, 8, 32, 64};
    for (size_t n = 0; n < sizeof(counts) / sizeof(counts[0]); n++) {
        ps_ui_model model;
        test_ui_fill_live(&model, false, true);
        model.active_screen = PS_SCREEN_ID_home;
        model.color_count = counts[n];
        for (uint32_t i = 0; i < model.color_count; i++)
            snprintf(model.colors[i], sizeof(model.colors[i]), "%06x", (unsigned)(i * 12345));
        ps_ui_build(lv_screen_active(), &model);
        ps_ui_show_screen(PS_SCREEN_ID_home);
        lv_obj_update_layout(ps_shell_content());
        char tag[32];
        snprintf(tag, sizeof(tag), "home-colors-%u", (unsigned)counts[n]);
        lv_refr_now(NULL);
        test_ui_dump_ppm(tag, lv_display_get_horizontal_resolution(NULL),
                         lv_display_get_vertical_resolution(NULL));
        lv_obj_t *caption = test_ui_find_label_text(ps_shell_content(), "COLORS", false);
        PS_CHECK(caption != NULL);
        if (!caption)
            continue;
        PS_CHECK(!lv_obj_is_hidden(caption));
        PS_CHECK(lv_obj_get_height(caption) > 0);
        lv_obj_t *body = lv_obj_get_parent(caption);
        PS_CHECK(lv_obj_get_child_count(body) == (uint32_t)(counts[n] ? counts[n] : 1) + 1);
        lv_area_t bounds;
        lv_obj_get_coords(body, &bounds);
        if (!counts[n]) {
            lv_obj_t *glyph = lv_obj_get_child(body, 1);
            lv_area_t ga;
            lv_obj_get_coords(glyph, &ga);
            PS_CHECK(ga.x1 >= bounds.x1 && ga.y1 >= bounds.y1);
            PS_CHECK(ga.x2 <= bounds.x2 && ga.y2 <= bounds.y2);
            PS_CHECK(lv_obj_get_width(glyph) > 0 && lv_obj_get_height(glyph) > 0);
        }
        for (uint32_t i = 1; i <= counts[n]; i++) {
            lv_obj_t *swatch = lv_obj_get_child(body, (int32_t)i);
            lv_area_t area;
            lv_obj_get_coords(swatch, &area);
            PS_CHECK(area.x1 >= bounds.x1 && area.y1 >= bounds.y1);
            PS_CHECK(area.x2 <= bounds.x2 && area.y2 <= bounds.y2);
            PS_CHECK(lv_obj_get_width(swatch) > 0);
            lv_color_t actual = lv_obj_get_style_bg_color(swatch, LV_PART_MAIN);
            uint32_t expected = (i - 1) * 12345;
            PS_CHECK(lv_obj_get_style_border_width(swatch, LV_PART_MAIN) == 1);
            if (expected == 0) {
                lv_color_t outline = ps_ui_m3_role_color(PS_UI_M3_ROLE_OUTLINE);
                PS_CHECK(actual.red == outline.red);
                PS_CHECK(actual.green == outline.green);
                PS_CHECK(actual.blue == outline.blue);
            } else {
                uint32_t shown = expected;
                if (ps_ui_m3_dark()) {
                    uint32_t peak = (expected >> 16) & 0xFFu;
                    if (((expected >> 8) & 0xFFu) > peak)
                        peak = (expected >> 8) & 0xFFu;
                    if ((expected & 0xFFu) > peak)
                        peak = expected & 0xFFu;
                    if (peak < 0x40u)
                        shown = ps_ui_m3_lighten_rgb(expected, 0.28f);
                }
                PS_CHECK(actual.red == (uint8_t)(shown >> 16));
                PS_CHECK(actual.green == (uint8_t)(shown >> 8));
                PS_CHECK(actual.blue == (uint8_t)shown);
            }
            for (uint32_t j = 1; j < i; j++) {
                lv_area_t other;
                lv_obj_get_coords(lv_obj_get_child(body, (int32_t)j), &other);
                PS_CHECK(area.x2 < other.x1 || other.x2 < area.x1 || area.y2 < other.y1 ||
                         other.y2 < area.y1);
            }
        }
        lv_obj_clean(lv_layer_top());
    }
}

static lv_obj_t *metric_value(lv_obj_t *root, const char *caption) {
    lv_obj_t *name = test_ui_find_label_text(root, caption, false);
    lv_obj_t *tile;
    if (!name)
        return NULL;
    tile = lv_obj_get_parent(name);
    if (!tile)
        return NULL;
    for (uint32_t i = 0; i < lv_obj_get_child_count(tile); i++) {
        lv_obj_t *child = lv_obj_get_child(tile, (int32_t)i);
        if (child != name && lv_obj_check_type(child, &lv_label_class))
            return child;
    }
    return NULL;
}

static bool label_equals(lv_obj_t *label, const char *expected) {
    return label && strcmp(lv_label_get_text(label), expected) == 0;
}

static void check_home_overview_temperatures(void) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *hotend;
    lv_obj_t *host;
    lv_obj_t *mcu;
    int32_t prev_hotend = lv_subject_get_int(ps_subj_hotend);
    int32_t prev_host = lv_subject_get_int(ps_subj_host_temp);
    int32_t prev_mcu = lv_subject_get_int(ps_subj_mcu_temp);

    test_ui_fill_live(&model, false, true);
    model.show_graph = false;
    model.overview_mode = 1;
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    lv_subject_set_int(ps_subj_hotend, -1);
    lv_subject_set_int(ps_subj_host_temp, -1);
    lv_subject_set_int(ps_subj_mcu_temp, -1);
    content = ps_shell_content();
    hotend = metric_value(content, "Toolhead");
    host = metric_value(content, "Host");
    PS_CHECK(label_equals(hotend, "--"));
    PS_CHECK(label_equals(host, "--"));
    PS_CHECK(test_ui_count_label_text(content, "-1\xC2\xB0", false) == 0);
    lv_subject_set_int(ps_subj_hotend, 215);
    lv_subject_set_int(ps_subj_host_temp, 48);
    PS_CHECK(label_equals(hotend, "215\xC2\xB0"));
    PS_CHECK(label_equals(host, "48\xC2\xB0"));
    PS_CHECK(test_ui_count_label_text(content, "-1\xC2\xB0", false) == 0);

    model.overview_mode = 3;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    lv_subject_set_int(ps_subj_hotend, -1);
    lv_subject_set_int(ps_subj_host_temp, -1);
    lv_subject_set_int(ps_subj_mcu_temp, -1);
    content = ps_shell_content();
    host = metric_value(content, "Host");
    mcu = metric_value(content, "MCU");
    PS_CHECK(label_equals(host, "--"));
    PS_CHECK(label_equals(mcu, "--"));
    PS_CHECK(test_ui_count_label_text(content, "-1\xC2\xB0", false) == 0);
    lv_subject_set_int(ps_subj_host_temp, 48);
    lv_subject_set_int(ps_subj_mcu_temp, 42);
    PS_CHECK(label_equals(host, "48\xC2\xB0"));
    PS_CHECK(label_equals(mcu, "42\xC2\xB0"));
    PS_CHECK(test_ui_count_label_text(content, "-1\xC2\xB0", false) == 0);

    lv_obj_clean(lv_layer_top());
    lv_subject_set_int(ps_subj_hotend, prev_hotend);
    lv_subject_set_int(ps_subj_host_temp, prev_host);
    lv_subject_set_int(ps_subj_mcu_temp, prev_mcu);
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
    const char *alert_subtitle = ps_ui_m3_tokens_compact() ? "View alerts" : "Nevermore";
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
    check_home_overview_temperatures();
}

void check_m22_home_typography(int32_t w, int32_t h) {
    check_colors_tile();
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
