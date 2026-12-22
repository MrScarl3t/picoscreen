#include "platform/ps_net_wifi.h"
#include "ps_ui_test_harness.h"
#include "ui/screens/ps_spools_filter.h"
#include <time.h>

typedef struct size_case {
    int32_t w;
    int32_t h;
} size_case;
#if PS_TIER_ID >= 3
static void capture_frame(const char *tag, int32_t w, int32_t h) {
    lv_obj_update_layout(lv_screen_active());
    lv_refr_now(NULL);
    test_ui_dump_ppm(tag, w, h);
}
static void capture_spools(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.caps.flags |= PS_CAP_MMU | PS_CAP_AFC;
    model.toolheads = 2;
    model.spools.lane_count = 2;
    ps_spools_host_reset();
    ps_spools_filter_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 0);
    ps_ui_refresh_screen();
    capture_frame("spools-all", w, h);
    ps_spools_filter_select(0);
    ps_ui_refresh_screen();
    capture_frame("spools-filtered-t0", w, h);
    ps_spools_filter_select(1);
    ps_ui_refresh_screen();
    capture_frame("spools-filtered-t1", w, h);
    ps_spools_filter_reset();
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 1);
    ps_ui_refresh_screen();
    capture_frame("spools-spoolman", w, h);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 0);
    ps_ui_refresh_screen();
    ps_spool_editor_open(ps_ui_layer(), ps_ui_ctx_get());
    capture_frame("m16-spool-editor", w, h);
    lv_obj_clean(ps_ui_layer());
}

static void capture_system(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.mock_usb_lan = false;
    model.caps.flags |= PS_CAP_MMU | PS_CAP_AFC;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    static const struct {
        ps_system_section section;
        const char *tag;
    } pages[] = {
        {PS_SYS_DISPLAY, "system-display"},
        {PS_SYS_HEALTH, "system-health"},
        {PS_SYS_MMU, "system-mmu"},
        {PS_SYS_GUIDE, "system-guide"},
    };
    for (size_t i = 0; i < sizeof(pages) / sizeof(pages[0]); ++i) {
        ps_system_section_set(pages[i].section);
        ps_ui_refresh_screen();
        capture_frame(pages[i].tag, w, h);
    }
    ps_modal_power(ps_ui_layer(), ps_ui_ctx_get());
    capture_frame("power-modal", w, h);
    lv_obj_clean(ps_ui_layer());
    PS_CHECK(setenv("PS_NET_IFACE", "ps-test-missing", 1) == 0);
    ps_system_network_reset();
    ps_system_section_set(PS_SYS_NETWORK);
    ps_ui_refresh_screen();
    const struct timespec delay = {.tv_nsec = 1000000};
    for (unsigned i = 0; i < 3000 && ps_wifi_job_busy(); ++i) {
        nanosleep(&delay, NULL);
        test_ui_advance_ms(10);
    }
    capture_frame("system-network-native", w, h);
    model.mock_usb_lan = true;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    ps_system_section_set(PS_SYS_NETWORK);
    ps_ui_refresh_screen();
    capture_frame("system-network-usb", w, h);
    PS_CHECK(unsetenv("PS_NET_IFACE") == 0);
    ps_system_section_set(PS_SYS_COUNT);
    ps_ui_refresh_screen();
    if (w == 800) {
        m3e_tokens_set_scale_pct(124);
        ps_ui_refresh_screen();
        capture_frame("system-124", w, h);
        m3e_tokens_set_scale_pct(100);
    }
}

static void capture_wizard(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(3);
    capture_frame("wizard-step3", w, h);
    ps_wizard_show_step(4);
    capture_frame("wizard-step4", w, h);
    ps_wizard_close();
}

static void capture_final_views(m3e_mode_t theme) {
    static const size_case sizes[] = {{532, 300}, {800, 480}, {1024, 600}};
    bool scaled = getenv("PS_UI_CAPTURE_124") != NULL;
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        int32_t w = sizes[i].w, h = sizes[i].h;
        if (scaled && w != 800)
            continue;
        PS_CHECK(display_create(w, h));
        render_view(PS_SCREEN_ID_home, false, false, theme, "home");
        render_view(PS_SCREEN_ID_home, false, true, theme, "temp-modal");
        ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
        render_view(PS_SCREEN_ID_print, false, false, theme, "print-files");
        lv_obj_t *sort = test_ui_find_label_text(ps_shell_content(), "Newest", true);
        if (!sort)
            sort = test_ui_find_label_text(ps_shell_content(), "Oldest", true);
        PS_CHECK(sort != NULL);
        if (sort) {
            lv_obj_send_event(lv_obj_get_parent(sort), LV_EVENT_CLICKED, NULL);
            capture_frame("print-files-sorted", w, h);
        }
        check_history_and_motion(w, h);
        render_view(PS_SCREEN_ID_print, true, false, theme, "print-active");
        ps_ui_set_screen_subtab(PS_SCREEN_ID_console, 0);
        render_view(PS_SCREEN_ID_console, false, false, theme, "console");
        capture_spools(w, h);
        capture_system(w, h);
        capture_wizard(w, h);
        render_dev_view(w, h);
        check_m17_tune(w, h);
        check_m21_calibrate_cfg(w, h);
        check_m21_macros_tab(w, h);
        check_m19_camera(w, h);
        check_exclude_modal(w, h);
        check_m21_guide_tour(w, h);
        check_m21_file_action_popups(w, h);
        check_m21_system_updates(w, h);
        check_m19_usb(w, h);
        lv_obj_clean(lv_layer_top());
    }
}
#endif
int main(void) {
    static const size_case sizes[] = {
        {800, 480}, {532, 300}, {480, 320}, {480, 800}, {720, 720}, {1024, 600},
    };
    check_shared_styles_reinit();
    lv_init();
    test_ui_harness_init();
    ps_ui_init();
#if PS_TIER_ID >= 3
    const char *capture = getenv("PS_UI_CAPTURE_THEME");
    if (capture) {
        capture_final_views(strcmp(capture, "light") == 0 ? M3E_MODE_LIGHT : M3E_MODE_DARK);
        test_ui_harness_destroy();
        return ps_test_report("ui-capture");
    }
#endif
#if PS_TIER_ID >= 3
    if (getenv("PS_ONLY_SPOOL_MATERIALS")) {
        PS_CHECK(display_create(532, 300));
        check_task4_materials(532, 300);
        test_ui_harness_destroy();
        return ps_test_report("spool-materials");
    }
#endif
    if (getenv("PS_ONLY_MESH")) {
        display_create(800, 480);
        check_m17_mesh(800, 480);
        return ps_test_report("ui");
    }
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        PS_CHECK(display_create(sizes[i].w, sizes[i].h));
        check_history_and_motion(sizes[i].w, sizes[i].h);
        render_view(0, false, false, M3E_MODE_DARK, "home");
        render_view(0, false, true, M3E_MODE_DARK, "temp-modal");
        render_view(0, false, false, M3E_MODE_LIGHT, "home-light");
        render_view(PS_SCREEN_ID_print, false, false, M3E_MODE_DARK, "print-files");
        render_view(PS_SCREEN_ID_print, true, false, M3E_MODE_DARK, "print-active");
        render_view(PS_SCREEN_ID_console, false, false, M3E_MODE_DARK, "console");
        render_view(PS_SCREEN_ID_system, false, false, M3E_MODE_DARK, "system");
#if PS_TIER_ID >= 3
        render_wave2_views(sizes[i].w, sizes[i].h);
        render_view(PS_SCREEN_ID_spools, false, false, M3E_MODE_DARK, "spools");
#endif
        if ((sizes[i].w == 800 && sizes[i].h == 480) || (sizes[i].w == 532 && sizes[i].h == 300)) {
            lv_mem_monitor_t mon;
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM start %u/%u max=%u frag=%u\n",
                    (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.total_size,
                    (unsigned)mon.max_used, (unsigned)mon.frag_pct);
            check_m22_home_typography(sizes[i].w, sizes[i].h);
            check_print_preview(sizes[i].w, sizes[i].h);
            check_wizard_render(sizes[i].w, sizes[i].h);
            check_print_header_sort_layout(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM wizard %u\n", (unsigned)(mon.total_size - mon.free_size));
            render_dev_view(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM dev %u\n", (unsigned)(mon.total_size - mon.free_size));
            check_lock_overlay(sizes[i].w, sizes[i].h);
            check_aod_overlay(sizes[i].w, sizes[i].h);
            check_fault_overlay(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM overlays %u\n", (unsigned)(mon.total_size - mon.free_size));
            check_home_overview_modes(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM overview %u\n", (unsigned)(mon.total_size - mon.free_size));
            check_m17_mesh(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM mesh %u\n", (unsigned)(mon.total_size - mon.free_size));
            check_m17_keyboard(sizes[i].w, sizes[i].h);
            if (sizes[i].w == 800 && sizes[i].h == 480) {
#if PS_THUMB_SLOTS > 0
                check_thumb_tiles_lvgl_heap(sizes[i].w, sizes[i].h);
#endif
            }
        }
        if (sizes[i].w == 532 && sizes[i].h == 300) {
            check_print_tap();
            check_theme_toggle_light();
            check_color_modal();
            check_rainbow_visible();
            check_scroll_preservation();
            check_nav_return_stack();
            check_print_folders(sizes[i].w, sizes[i].h);
#if PS_THUMB_SLOTS > 0
            check_thumb_tiles_lvgl_heap(sizes[i].w, sizes[i].h);
#endif
            check_stats_modal(sizes[i].w, sizes[i].h);
            check_exclude_modal(sizes[i].w, sizes[i].h);
            check_alerts_modal(sizes[i].w, sizes[i].h);
            check_m17_tune(sizes[i].w, sizes[i].h);
            check_m17_autocomplete(sizes[i].w, sizes[i].h);
            check_m17_console_tabs();
            check_tab_memory_and_retap();
            check_m21_macros_tab(sizes[i].w, sizes[i].h);
            check_m21_calibrate_cfg(sizes[i].w, sizes[i].h);
            check_m21_guide_tour(sizes[i].w, sizes[i].h);
            check_m21_wizard_finish_tour();
            check_m21_wizard_job_notice(sizes[i].w, sizes[i].h);
            check_m21_print_gating_density(sizes[i].w, sizes[i].h);
            check_print_layout_control_table();
            check_display_policy_locks();
            check_print_titles_and_badges(sizes[i].w, sizes[i].h);
            check_m21_file_action_popups(sizes[i].w, sizes[i].h);
#if PS_TIER_ID >= 3
            check_task4_materials(sizes[i].w, sizes[i].h);
            check_m21_spools_pick(sizes[i].w, sizes[i].h);
            check_m21_spools_remaining(sizes[i].w, sizes[i].h);
            check_m21_system_updates(sizes[i].w, sizes[i].h);
#endif
            check_m18_calibration(sizes[i].w, sizes[i].h);
            check_m19_camera(sizes[i].w, sizes[i].h);
            check_m19_dryer(sizes[i].w, sizes[i].h);
            check_m19_usb(sizes[i].w, sizes[i].h);
            check_m19_chamber(sizes[i].w, sizes[i].h);
#if PS_TIER_ID >= 3
            check_spools_mmu(sizes[i].w, sizes[i].h);
#endif
        }
    }
    check_command_feedback_toast();
    check_temp_apply_toast();
    check_temp_stepper();
    check_printer_history_reset();
    check_delete_registration_failure();
    check_setting_observer();
    check_extended_settings();
    check_font_switch();
    check_dev_settings();
    check_cfg_preview();
    check_cfg_io();
    check_network_keyboard_rebuild();
    check_cfg_reset();
    check_status_banner();
    check_overlay_cleanup();
    check_m17_autocomplete_direct();
    PS_CHECK(display_create(800, 480));
    m3e_tokens_set_scale_pct(100);
    ps_policy_reset();
    check_estop_offline_modal();
    check_concurrent_intent_confirms();
    check_wizard_estop_caption();
    check_home_alerts_tile_800x480();
    check_screen_size_controls_800x480();
    check_wizard_screen_size_800x480();
    ps_policy_reset();
    ps_ui_set_setting_observer(NULL, NULL);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    m3e_tokens_set_scale_pct(100);
    test_ui_harness_destroy();
    return ps_test_report("ui");
}
