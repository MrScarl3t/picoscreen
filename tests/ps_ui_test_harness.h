/* Private shared UI test harness and domain test entry points. */
#ifndef PS_UI_TEST_HARNESS_H
#define PS_UI_TEST_HARNESS_H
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

typedef struct file_intent_capture {
    int calls;
    ps_intent_kind kind;
    bool confirmed;
    bool bed_mesh;
    bool level;
    bool purge;
    char text[PS_UI_PATH_MAX];
    char dest[PS_UI_PATH_MAX];
} file_intent_capture;

bool display_create(int32_t w, int32_t h);
bool dominant_is_light(int32_t w, int32_t h);
int saturated_pixels_in(lv_obj_t *obj);
lv_obj_t *find_vertical_scrollable(lv_obj_t *obj);
lv_obj_t *find_rainbow_button(lv_obj_t *obj);
lv_obj_t *rainbow_pill(lv_obj_t *content);
void collect_sliders(lv_obj_t *obj, lv_obj_t **out, int *count, int max);
lv_obj_t *find_square_obj(lv_obj_t *obj, int32_t min_size);
ps_err_t sink_capture_file_intent(const ps_command_intent *intent, void *user_data);
void mock_flat_files(ps_ui_model *model, uint8_t count);
void render_dev_view(int32_t w, int32_t h);
void render_view(int32_t screen, bool printing, bool modal, m3e_mode_t theme, const char *tag);
void render_wave2_views(int32_t w, int32_t h);
void check_print_preview(int32_t w, int32_t h);
uint32_t test_ui_region_hash(lv_obj_t *obj);
void check_command_feedback_toast(void);
void check_temp_apply_toast(void);
void check_temp_stepper(void);
void check_adaptive_preheat(void);
void check_setting_observer(void);
void check_font_switch(void);
void check_theme_toggle_light(void);
void check_color_modal(void);
void check_rainbow_visible(void);
void check_wizard_render(int32_t w, int32_t h);
void check_scroll_preservation(void);
void check_nav_return_stack(void);
void check_print_tap(void);
void check_spools_mmu(int32_t w, int32_t h);
int file_card_rows(lv_obj_t *content, const char *const *names, uint32_t count, int32_t *card_width,
                   int32_t *container_width);
void check_print_header_row(lv_obj_t *content);
lv_obj_t *build_print_files_view(const ps_ui_model *model, int32_t w, int32_t h, const char *tag);
void check_print_header_sort_layout(int32_t w, int32_t h);
void check_m21_print_gating_density(int32_t w, int32_t h);
void check_print_layout_control_table(void);
void check_display_policy_locks(void);
void check_ui_event_transitions(void);
void check_print_titles_and_badges(int32_t w, int32_t h);
void check_m21_file_action_popups(int32_t w, int32_t h);
void check_thumb_tiles_lvgl_heap(int32_t w, int32_t h);
void check_printer_history_reset(void);
void check_delete_registration_failure(void);
void check_phase3b_widgets(void);
void check_history_and_motion(int32_t w, int32_t h);
void check_shared_styles_reinit(void);
void check_console_terminal(int32_t w, int32_t h, m3e_mode_t theme);
void test_ui_harness_init(void);
void test_ui_harness_destroy(void);
bool test_ui_render_enabled(void);
#endif
