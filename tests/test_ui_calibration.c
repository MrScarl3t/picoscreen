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

typedef struct cal_cfg_capture {
    int attempts;
    int sets;
    int fail_at;
    char keys[8][32];
    char values[8][32];
} cal_cfg_capture;

static bool cal_cfg_set(const char *key, const char *value, void *user) {
    cal_cfg_capture *capture = user;
    if (!capture)
        return false;
    capture->attempts++;
    if (capture->fail_at > 0 && capture->attempts == capture->fail_at)
        return false;
    if (capture->sets < 8) {
        snprintf(capture->keys[capture->sets], sizeof(capture->keys[0]), "%s", key ? key : "");
        snprintf(capture->values[capture->sets], sizeof(capture->values[0]), "%s",
                 value ? value : "");
    }
    capture->sets++;
    return true;
}

bool near_int(int32_t actual, int32_t expected, int32_t tolerance) {
    int32_t diff = actual - expected;
    if (diff < 0)
        diff = -diff;
    return diff <= tolerance;
}

static void cal_logical_target(int32_t index, int32_t w, int32_t h, int32_t *lx, int32_t *ly) {
    static const int32_t pct_x[5] = {15, 85, 85, 15, 50};
    static const int32_t pct_y[5] = {15, 15, 85, 85, 50};
    *lx = (w - 1) * pct_x[index] / 100;
    *ly = (h - 1) * pct_y[index] / 100;
}

static void cal_physical(int32_t rotation, int32_t lx, int32_t ly, int32_t w, int32_t h,
                         int32_t *px, int32_t *py, int32_t *pw, int32_t *ph) {
    if (rotation == 90) {
        *px = h - 1 - ly;
        *py = lx;
        *pw = h;
        *ph = w;
    } else if (rotation == 180) {
        *px = w - 1 - lx;
        *py = h - 1 - ly;
        *pw = w;
        *ph = h;
    } else if (rotation == 270) {
        *px = ly;
        *py = w - 1 - lx;
        *pw = h;
        *ph = w;
    } else {
        *px = lx;
        *py = ly;
        *pw = w;
        *ph = h;
    }
}

static int32_t cal_raw_axis(int32_t origin, int32_t value, int32_t extent) {
    double scaled = (double)value * 4096.0 / (double)(extent - 1);
    return origin + (int32_t)(scaled + 0.5);
}

static void cal_feed_all(int32_t rotation, int32_t w, int32_t h) {
    for (int32_t i = 0; i < 5; i++) {
        int32_t lx, ly, px, py, pw, ph;
        cal_logical_target(i, w, h, &lx, &ly);
        cal_physical(rotation, lx, ly, w, h, &px, &py, &pw, &ph);
        int32_t rx = cal_raw_axis(127, px, pw);
        int32_t ry = cal_raw_axis(91, py, ph);
        ps_calibration_feed(rx, ry, true);
        if (i < 4) {
            ps_calibration_feed(rx, ry, true);
            ps_calibration_feed(rx, ry, false);
        }
    }
}

static void check_cal_cfg_values(const cal_cfg_capture *cfg) {
    PS_CHECK(cfg->attempts == 4 && cfg->sets == 4);
    PS_CHECK(strcmp(cfg->keys[0], "touch.min_x") == 0);
    PS_CHECK(strcmp(cfg->keys[1], "touch.max_x") == 0);
    PS_CHECK(strcmp(cfg->keys[2], "touch.min_y") == 0);
    PS_CHECK(strcmp(cfg->keys[3], "touch.max_y") == 0);
    PS_CHECK(near_int(atoi(cfg->values[0]), 127, 4));
    PS_CHECK(near_int(atoi(cfg->values[1]), 4223, 4));
    PS_CHECK(near_int(atoi(cfg->values[2]), 91, 4));
    PS_CHECK(near_int(atoi(cfg->values[3]), 4187, 4));
}

void check_m18_calibration(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.rotation = 0;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());

    lv_obj_t *content = ps_shell_content();
    lv_obj_t *label = test_ui_find_label_text(content, "Calibrate touch", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    PS_CHECK(ps_calibration_active());
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "Touch calibration 1/5", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Tap the target", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m18-calibration", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    lv_obj_t *cancel = test_ui_find_label_text(layer, "Cancel", false);
    PS_CHECK(cancel != NULL);
    if (cancel)
        lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(1);
    PS_CHECK(!ps_calibration_active());

    cal_cfg_capture cfg;
    action_capture action;
    memset(&cfg, 0, sizeof(cfg));
    memset(&action, 0, sizeof(action));
    ps_ui_set_cfg_io(NULL, cal_cfg_set, &cfg);
    ps_ui_set_action_observer(capture_action, &action);

    ps_calibration_open();
    PS_CHECK(ps_calibration_active());
    for (int i = 0; i < 5; i++) {
        ps_calibration_feed(500, 500, true);
        ps_calibration_feed(500, 500, false);
    }
    PS_CHECK(ps_calibration_active());
    PS_CHECK(cfg.attempts == 0 && action.calls == 0);
    PS_CHECK(test_ui_find_label_text(layer, "Touch calibration 1/5", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Touch calibration invalid; try again", false) != NULL);
    ps_calibration_close();
    PS_CHECK(!ps_calibration_active());
    lv_obj_clean(lv_layer_top());

    memset(&cfg, 0, sizeof(cfg));
    memset(&action, 0, sizeof(action));
    ps_calibration_open();
    PS_CHECK(ps_calibration_active());
    cal_feed_all(0, w, h);
    PS_CHECK(!ps_calibration_active());
    check_cal_cfg_values(&cfg);
    PS_CHECK(action.calls == 1 && action.action == PS_UI_ACTION_SAVE_CONFIG);
    PS_CHECK(test_ui_find_label_text(layer, "Touch calibration saved", false) != NULL);

    lv_obj_clean(lv_layer_top());
    model.rotation = 90;
    ps_ui_set_model(&model);
    memset(&cfg, 0, sizeof(cfg));
    memset(&action, 0, sizeof(action));
    ps_calibration_open();
    cal_feed_all(90, w, h);
    PS_CHECK(!ps_calibration_active());
    check_cal_cfg_values(&cfg);
    PS_CHECK(action.calls == 1 && action.action == PS_UI_ACTION_SAVE_CONFIG);

    lv_obj_clean(lv_layer_top());
    model.rotation = 0;
    ps_ui_set_model(&model);
    memset(&cfg, 0, sizeof(cfg));
    cfg.fail_at = 2;
    memset(&action, 0, sizeof(action));
    ps_calibration_open();
    cal_feed_all(0, w, h);
    PS_CHECK(!ps_calibration_active());
    PS_CHECK(cfg.attempts == 3 && cfg.sets == 2);
    PS_CHECK(strcmp(cfg.keys[0], "touch.min_x") == 0);
    PS_CHECK(strcmp(cfg.keys[1], "touch.min_x") == 0);
    PS_CHECK(strcmp(cfg.values[1], "0") == 0);
    PS_CHECK(action.calls == 0);
    PS_CHECK(test_ui_find_label_text(layer, "Could not save touch calibration", false) != NULL);

    ps_ui_set_cfg_io(NULL, NULL, NULL);
    ps_ui_set_action_observer(NULL, NULL);
    lv_obj_clean(lv_layer_top());
    PS_CHECK(!ps_calibration_active());
    ps_system_section_set(PS_SYS_COUNT);
}
