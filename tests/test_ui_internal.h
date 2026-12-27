/* Internal shared UI test support and entry points. */
#ifndef TEST_UI_INTERNAL_H
#define TEST_UI_INTERNAL_H
#include "core/ps_intent.h"
#include "ui/ps_ui.h"
void test_ui_fill_live(ps_ui_model *, bool, bool);
void test_ui_dump_ppm(const char *, int32_t, int32_t);
void test_ui_render_system_pages(int32_t, int32_t);
int test_ui_distinct_colors(int32_t, int32_t);
lv_obj_t *test_ui_find_label_text(lv_obj_t *, const char *, bool);
int test_ui_count_label_text(lv_obj_t *, const char *, bool);
lv_obj_t *test_ui_label_button(lv_obj_t *, const char *);
void test_ui_click_label_button(lv_obj_t *, const char *);
lv_obj_t *test_ui_find_textarea(lv_obj_t *);
void check_m17_autocomplete(int32_t, int32_t);
void check_m17_autocomplete_direct(void);
void test_ui_advance_ms(uint32_t);
void check_lock_overlay(int32_t, int32_t);
void check_aod_overlay(int32_t, int32_t);
void check_fault_overlay(int32_t, int32_t);
void check_status_banner(void);
void check_estop_offline_modal(void);
void check_concurrent_intent_confirms(void);
void check_wizard_estop_caption(void);
void check_overlay_cleanup(void);
void check_stats_modal(int32_t, int32_t);
void check_exclude_modal(int32_t, int32_t);
void check_alerts_modal(int32_t, int32_t);
typedef struct gcode_capture {
    int calls;
    ps_intent_kind kind;
    uint32_t completion_tag;
    char text[PS_GCODE_MAX];
} gcode_capture;

lv_obj_t *find_card_by_title(lv_obj_t *, const char *);
ps_err_t sink_capture_gcode(const ps_command_intent *, void *);
void check_m17_tune(int32_t, int32_t);
void check_m17_mesh(int32_t, int32_t);
bool effectively_visible(lv_obj_t *);
void check_m21_guide_tour(int32_t, int32_t);
void check_m21_wizard_finish_tour(void);
void check_m21_wizard_job_notice(int32_t, int32_t);
typedef struct setting_capture {
    int calls;
    ps_ui_setting_kind kind;
    int32_t value;
} setting_capture;

void capture_setting(ps_ui_setting_kind, int32_t, void *);
int segment_disabled_state(lv_obj_t *, const char *);
void check_screen_size_controls_800x480(void);
void check_wizard_screen_size_800x480(void);
void check_home_alerts_tile_800x480(void);
void check_m22_home_typography(int32_t, int32_t);
void test_camera_discovery(void);
void check_m19_camera(int32_t, int32_t);
void check_home_overview_modes(int32_t, int32_t);
void check_print_folders(int32_t, int32_t);
void mock_folder_files(ps_ui_model *);
void check_m17_keyboard(int32_t, int32_t);
void check_m17_console_tabs(void);
void check_tab_memory_and_retap(void);
int checked_tab_count(lv_obj_t *);
void check_m19_chamber(int32_t, int32_t);
void check_m21_macros_tab(int32_t, int32_t);
void check_useful_commands(void);
void check_m19_dryer(int32_t, int32_t);
void check_cfg_preview(void);
void check_cfg_io(void);
void check_network_keyboard_rebuild(void);
void check_cfg_reset(void);
int count_buttons(lv_obj_t *);
lv_obj_t *tile_card_for_label(lv_obj_t *, const char *);
void mock_usb_files(ps_ui_model *);
void check_m19_usb(int32_t, int32_t);
void check_m21_calibrate_cfg(int32_t, int32_t);
typedef struct action_capture {
    int calls;
    ps_ui_action action;
    int32_t arg;
} action_capture;

bool capture_action(ps_ui_action, int32_t, void *);
bool near_int(int32_t, int32_t, int32_t);
void check_m18_calibration(int32_t, int32_t);
void check_extended_settings(void);
typedef struct setting_case {
    ps_ui_setting_kind kind;
    int32_t input;
    int32_t expected;
} setting_case;

void check_dev_settings(void);
#if PS_TIER_ID >= 3
void check_m19_spools_toolbar(int32_t, int32_t);
bool float_near(float, float, float);
void check_m21_spools_pick(int32_t, int32_t);
void check_task4_materials(int32_t, int32_t);
void check_task5_color_grid(int32_t, int32_t);
void check_task6_group_padding(int32_t, int32_t);
void capture_spools(int32_t, int32_t);
void capture_wizard(int32_t, int32_t);
void check_task9_spool_layout(int32_t, int32_t);
void check_task11_spool_activity(int32_t, int32_t);
void check_task10_sorter(int32_t, int32_t);
void check_m21_spools_remaining(int32_t, int32_t);
void check_task8_editor_fit(void);
void check_m21_system_updates(int32_t, int32_t);
#endif
#endif
