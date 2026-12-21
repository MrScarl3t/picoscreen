#include "ps_ui_test_harness.h"

typedef struct size_case {
    int32_t w;
    int32_t h;
} size_case;
int main(void) {
    static const size_case sizes[] = {
        {800, 480}, {532, 300}, {480, 320}, {480, 800}, {720, 720}, {1024, 600},
    };
    check_shared_styles_reinit();
    lv_init();
    test_ui_harness_init();
    ps_ui_init();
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
