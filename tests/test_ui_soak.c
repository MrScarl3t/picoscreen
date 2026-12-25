/*
 * Purpose: ASan/UBSan navigation soak across tabs, subtabs, folders, themes, and modals.
 * Ownership: Test owns the display buffer and temporary LVGL tree; no files written.
 * Threading: Single-threaded; LVGL initialized once.
 * Lifetime: One headless display allocated per resolution and freed at end.
 * Related: ui/ps_ui.h, sim/ps_mock.c, tests/ps_test_util.h
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#include "config/ps_policy.h"
#include "ps_mock.h"
#include "ps_test_util.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/screens/ps_modal_camera.h"
#include "ui/screens/ps_modal_color.h"
#include "ui/screens/ps_modal_dryer.h"
#include "ui/widgets/ps_ui_widgets.h"
#if PS_TIER_ID >= 3
#include "ui/screens/ps_modal_mmu_path.h"
#endif
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_wizard.h"

static uint16_t *s_fb;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)area;
    (void)px_map;
    lv_display_flush_ready(disp);
}

static bool display_create(int32_t w, int32_t h) {
    lv_display_t *old = lv_display_get_default();
    if (old)
        lv_display_delete(old);
    free(s_fb);
    s_fb = malloc((size_t)w * (size_t)h * sizeof(uint16_t));
    if (!s_fb)
        return false;
    lv_display_t *disp = lv_display_create(w, h);
    lv_display_set_buffers(disp, s_fb, NULL, (uint32_t)((size_t)w * (size_t)h * 2),
                           LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, flush_cb);
    return true;
}

static void fill_live(ps_ui_model *model) {
    memset(model, 0, sizeof(*model));
    ps_mock_fill(model, false, true);
    model->link_state = PS_LINK_LIVE;
}

static lv_obj_t *find_label(lv_obj_t *obj, const char *text) {
    if (!obj)
        return NULL;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char *label = lv_label_get_text(obj);
        if (label && strcmp(label, text) == 0)
            return obj;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_label(lv_obj_get_child(obj, (int32_t)i), text);
        if (found)
            return found;
    }
    return NULL;
}

static lv_obj_t *find_label_prefix(lv_obj_t *obj, const char *prefix) {
    if (!obj)
        return NULL;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char *label = lv_label_get_text(obj);
        if (label && strncmp(label, prefix, strlen(prefix)) == 0)
            return obj;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_label_prefix(lv_obj_get_child(obj, (int32_t)i), prefix);
        if (found)
            return found;
    }
    return NULL;
}

static void mock_folder_files(ps_ui_model *model) {
    static const char *const paths[] = {"calibration/cube.gcode", "calibration/test.gcode",
                                        "root.gcode", "sub/deep/part.gcode"};
    static const char *const names[] = {"cube.gcode", "test.gcode", "root.gcode", "part.gcode"};
    model->file_count = 4;
    for (uint8_t i = 0; i < model->file_count; i++) {
        snprintf(model->files[i].name, sizeof(model->files[i].name), "%s", names[i]);
        snprintf(model->files[i].path, sizeof(model->files[i].path), "%s", paths[i]);
        snprintf(model->files[i].filament_type, sizeof(model->files[i].filament_type), "PLA");
        model->files[i].size = 100000u + (uint64_t)i * 1000u;
        model->files[i].modified = 1700000000 + (int64_t)i * 100;
    }
}

static void test_ui_advance_ms(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i += 10) {
        lv_tick_inc(10);
        lv_timer_handler();
    }
}

static uint32_t lv_used_bytes(void) {
    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);
    return (uint32_t)(mon.total_size - mon.free_size);
}

static void run_folders(ps_ui_model *model) {
    fill_live(model);
    mock_folder_files(model);
    model->active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_print_folders_sync(model);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    lv_obj_t *cal = find_label(ps_shell_content(), "calibration");
    if (cal) {
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(cal)));
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    }
    test_ui_advance_ms(1);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    lv_obj_t *crumb = find_label(ps_shell_content(), LV_SYMBOL_LEFT " calibration");
    if (crumb)
        lv_obj_send_event(lv_obj_get_parent(crumb), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(1);
    lv_obj_update_layout(ps_shell_content());
}

static void run_modals(ps_ui_model *model) {
    fill_live(model);
    model->active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_t *layer = ps_ui_layer();
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    for (size_t i = 0; i < 8; i++) {
        lv_obj_clean(layer);
        lv_obj_clean(lv_layer_top());
        switch (i) {
        case 0:
            ps_modal_temp(layer, ctx, "Toolhead", PS_HEATER_TOOLHEAD, 215);
            break;
        case 1:
            ps_modal_motion(layer, ctx);
            break;
        case 2:
            ps_modal_preheat(layer, ctx);
            break;
        case 3:
            ps_modal_light(layer, ctx);
            break;
        case 4:
            ps_modal_fans(layer, ctx);
            break;
        case 5:
            ps_modal_alerts(layer, ctx);
            break;
        case 6:
            ps_modal_power(layer, ctx);
            break;
        default:
            ps_modal_stats(layer, ctx);
            break;
        }
        lv_refr_now(lv_display_get_default());
    }
    lv_obj_clean(layer);
    ps_modal_camera_open(layer, ctx);
    lv_refr_now(lv_display_get_default());
    lv_obj_clean(layer);
    ps_modal_dryer_open(layer);
    lv_refr_now(lv_display_get_default());
    lv_obj_clean(layer);
    ps_modal_color_open(layer);
    lv_refr_now(lv_display_get_default());
    lv_obj_clean(layer);
#if PS_TIER_ID >= 3
    ps_modal_mmu_path_open(layer, ctx);
    lv_refr_now(lv_display_get_default());
    lv_obj_clean(layer);
#endif
    lv_obj_clean(lv_layer_top());
    if (ps_wizard_active())
        ps_wizard_close();
    ps_wizard_open();
    lv_refr_now(lv_display_get_default());
    ps_wizard_close();
    lv_obj_clean(lv_layer_top());
}

static void check_console_empty_state(void) {
    ps_ui_model model;
    fill_live(&model);
    model.console_count = 0;
    model.active_screen = PS_SCREEN_ID_console;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_console, 0);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    PS_CHECK(find_label_prefix(ps_shell_content(), "No console output yet.") != NULL);
    PS_CHECK(find_label_prefix(ps_shell_content(), "Waiting for Moonraker...") == NULL);
    model.link_state = PS_LINK_DISCONNECTED;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    PS_CHECK(find_label_prefix(ps_shell_content(), "Waiting for Moonraker...") != NULL);
}

int main(void) {
    typedef struct size_case {
        int32_t w;
        int32_t h;
    } size_case_soak;
    static const size_case_soak sizes[] = {{532, 300}, {800, 480}};
    static const ps_ui_m3_mode_t modes[] = {PS_UI_M3_MODE_DARK, PS_UI_M3_MODE_LIGHT};
    lv_init();
    ps_ui_init();
    ps_policy_reset();
    uint32_t baseline = 0;
    for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        PS_CHECK(display_create(sizes[s].w, sizes[s].h));
        if (s == 0)
            check_console_empty_state();
        for (size_t m = 0; m < sizeof(modes) / sizeof(modes[0]); m++) {
            for (int seed = 0; seed < 2; seed++) {
                ps_ui_model model;
                fill_live(&model);
                model.theme = modes[m];
                model.seed = seed == 0 ? 0x6750A4u : 0x00B0FFu;
                model.active_screen = PS_SCREEN_ID_home;
                lv_obj_clean(lv_layer_top());
                ps_ui_build(lv_screen_active(), &model);
                for (int32_t screen = 0; screen < ps_ui_screen_count(); screen++) {
                    ps_ui_tab_root(screen);
                    for (int32_t sub = 0; sub < 4; sub++) {
                        ps_ui_set_screen_subtab(screen, sub);
                        ps_ui_show_screen(screen);
                        lv_refr_now(lv_display_get_default());
                    }
                    ps_ui_tab_root(screen);
                }
                run_folders(&model);
                run_modals(&model);
                if (baseline == 0)
                    baseline = lv_used_bytes();
            }
            lv_obj_clean(lv_screen_active());
            lv_obj_clean(lv_layer_top());
            uint32_t used = lv_used_bytes();
            fprintf(stderr, "soak %dx%d mode=%d used=%u baseline=%u\n", (int)sizes[s].w,
                    (int)sizes[s].h, (int)modes[m], (unsigned)used, (unsigned)baseline);
            PS_CHECK(used <= baseline + 8192u);
        }
    }
    free(s_fb);
    s_fb = NULL;
    return ps_test_report("ui_soak");
}
