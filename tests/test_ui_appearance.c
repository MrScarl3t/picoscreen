#include "ps_ui_test_harness.h"

void check_setting_observer(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.rotation = 0;
    model.backlight = 80;
    model.auto_sleep = 600;
    model.motion_level = 1;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    setting_capture capture = {0};
    ps_ui_set_setting_observer(capture_setting, &capture);

    ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, 150);
    PS_CHECK(capture.calls == 1 && capture.kind == PS_UI_SETTING_BACKLIGHT && capture.value == 100);
    PS_CHECK(ps_ui_model_get()->backlight == 100);
    ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, -5);
    PS_CHECK(capture.calls == 2 && capture.value == 0);
    PS_CHECK(ps_ui_model_get()->backlight == 0);

    ps_ui_notify_setting(PS_UI_SETTING_AUTO_SLEEP, 9999);
    PS_CHECK(capture.calls == 3 && capture.kind == PS_UI_SETTING_AUTO_SLEEP &&
             capture.value == 3600);
    PS_CHECK(ps_ui_model_get()->auto_sleep == 3600);

    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, 7);
    PS_CHECK(capture.calls == 4 && capture.kind == PS_UI_SETTING_MOTION_LEVEL &&
             capture.value == 2);
    PS_CHECK(ps_ui_model_get()->motion_level == 2);
    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, 1);
    PS_CHECK(ps_ui_model_get()->motion_level == 1);

    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, 45);
    PS_CHECK(capture.calls == 5);
    PS_CHECK(ps_ui_model_get()->rotation == 0);
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, 90);
    PS_CHECK(capture.calls == 6 && capture.kind == PS_UI_SETTING_ROTATION && capture.value == 90);
    PS_CHECK(ps_ui_model_get()->rotation == 90);

    ps_ui_rebuild();
    lv_refr_now(lv_display_get_default());
    ps_ui_refresh_screen();
    lv_refr_now(lv_display_get_default());
    PS_CHECK(test_ui_distinct_colors(lv_display_get_horizontal_resolution(NULL),
                                     lv_display_get_vertical_resolution(NULL)) >= 3);
    ps_ui_set_setting_observer(NULL, NULL);
}

typedef struct font_probe {
    const lv_font_t *want;
    int labels;
    int matches;
} font_probe;

static lv_obj_tree_walk_res_t font_probe_cb(lv_obj_t *obj, void *user) {
    font_probe *probe = user;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        probe->labels++;
        if (lv_obj_get_style_text_font(obj, LV_PART_MAIN) == probe->want)
            probe->matches++;
    }
    return LV_OBJ_TREE_WALK_NEXT;
}

static int count_labels_with_font(lv_obj_t *root, const lv_font_t *font, int *labels) {
    font_probe probe = {font, 0, 0};
    lv_obj_tree_walk(root, font_probe_cb, &probe);
    if (labels)
        *labels = probe.labels;
    return probe.matches;
}

void check_font_switch(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.font = 1;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    int labels = 0;
    PS_CHECK(count_labels_with_font(lv_screen_active(), &lv_font_unscii_16, &labels) == 0);
    PS_CHECK(labels > 0);

    ps_ui_notify_setting(PS_UI_SETTING_FONT, 2);
    PS_CHECK(ps_ui_model_get()->font == 2);
    model.font = 2;
    ps_ui_set_model(&model);
    const lv_font_t *mono_font = ps_ui_m3_font_resolve(&lv_font_montserrat_14);
    PS_CHECK(mono_font != &lv_font_montserrat_14);
    int mono = count_labels_with_font(lv_screen_active(), mono_font, &labels);
    PS_CHECK(labels > 0 && mono > 0 && mono < labels);

    model.font = 1;
    ps_ui_set_model(&model);
    mono = count_labels_with_font(lv_screen_active(), mono_font, &labels);
    PS_CHECK(labels > 0 && mono == 0);
}
typedef struct theme_capture {
    int calls;
    ps_ui_m3_mode_t mode;
    uint32_t seed;
} theme_capture;

static void capture_theme(ps_ui_m3_mode_t mode, uint32_t seed, void *user) {
    theme_capture *capture = user;
    capture->calls++;
    capture->mode = mode;
    capture->seed = seed;
}

void check_theme_toggle_light(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 205);
    PS_CHECK(ps_temp_open_dialog != NULL);
    ps_ui_theme_toggle();
    lv_obj_update_layout(ps_ui_layer());
    PS_CHECK(ps_ui_model_get()->theme == PS_UI_M3_MODE_LIGHT);
    PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(lv_screen_active(), LV_PART_MAIN),
                         ps_ui_m3_role_color(PS_UI_M3_ROLE_SURFACE)));
    if (ps_temp_open_dialog) {
        lv_color_t bg = lv_obj_get_style_bg_color(ps_temp_open_dialog, LV_PART_MAIN);
        PS_CHECK(lv_color_eq(bg, ps_ui_m3_role_color(PS_UI_M3_ROLE_SURFACE_CONTAINER)));
    }
    lv_obj_clean(ps_ui_layer());
    lv_refr_now(lv_display_get_default());
    int32_t w = lv_display_get_horizontal_resolution(NULL);
    int32_t h = lv_display_get_vertical_resolution(NULL);
    PS_CHECK(dominant_is_light(w, h));
    ps_system_section_set(PS_SYS_COUNT);
}

void check_color_modal(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());

    lv_obj_t *view_mode = test_ui_find_label_text(ps_shell_content(), "View Mode", false);
    PS_CHECK(view_mode != NULL);
    if (view_mode) {
        lv_obj_send_event(view_mode, LV_EVENT_LONG_PRESSED, NULL);
        PS_CHECK(test_ui_find_label_text(ps_ui_layer(), "Choose the Home overview panel", true) !=
                 NULL);
        lv_obj_clean(ps_ui_layer());
    }

    lv_obj_t *rainbow = find_rainbow_button(ps_shell_content());
    PS_CHECK(rainbow != NULL);
    if (!rainbow)
        return;
    lv_obj_send_event(rainbow, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == 1);

    if (lv_display_get_vertical_resolution(NULL) <= 320) {
        lv_obj_t *details = test_ui_find_label_text(ps_ui_layer(), "Color details", false);
        PS_CHECK(details != NULL);
        if (details)
            lv_obj_send_event(lv_obj_get_parent(details), LV_EVENT_CLICKED, NULL);
    }

    lv_obj_t *sliders[3] = {NULL, NULL, NULL};
    int slider_count = 0;
    collect_sliders(ps_ui_layer(), sliders, &slider_count, 3);
    PS_CHECK(slider_count == 3);
    if (slider_count == 3) {
        ps_ui_m3_slider_set_value(sliders[0], 120);
        ps_ui_m3_slider_set_value(sliders[1], 100);
        ps_ui_m3_slider_set_value(sliders[2], 50);
        for (int i = 0; i < 3; i++)
            lv_obj_send_event(sliders[i], LV_EVENT_VALUE_CHANGED, NULL);
    }
    lv_obj_t *hex = test_ui_find_label_text(ps_ui_layer(), "#", true);
    PS_CHECK(hex != NULL && strcmp(lv_label_get_text(hex), "#00FF00") == 0);

    theme_capture tc = {0};
    action_capture ac = {0};
    ps_ui_set_theme_observer(capture_theme, &tc);
    ps_ui_set_action_observer(capture_action, &ac);
    lv_obj_t *apply = test_ui_find_label_text(ps_ui_layer(), "Apply", false);
    PS_CHECK(apply != NULL && lv_obj_get_parent(apply) != NULL);
    if (apply)
        lv_obj_send_event(lv_obj_get_parent(apply), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(30);
    uint32_t expected = 255u << 8;
    PS_CHECK(tc.calls == 1 && tc.seed == expected && tc.mode == PS_UI_M3_MODE_DARK);
    PS_CHECK(ps_ui_model_get()->seed == expected);
    PS_CHECK(ps_ui_m3_tokens_seed() == expected);
    PS_CHECK(ac.calls == 1 && ac.action == PS_UI_ACTION_SAVE_CONFIG && ac.arg == 0);
    PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == 0);

    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *rainbow2 = find_rainbow_button(ps_shell_content());
    PS_CHECK(rainbow2 != NULL);
    if (rainbow2) {
        lv_obj_send_event(rainbow2, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
        lv_obj_t *cancel = test_ui_find_label_text(ps_ui_layer(), "Cancel", false);
        PS_CHECK(cancel != NULL && lv_obj_get_parent(cancel) != NULL);
        if (cancel)
            lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
        test_ui_advance_ms(30);
        PS_CHECK(ps_ui_model_get()->seed == expected);
        PS_CHECK(tc.calls == 1 && ac.calls == 1);
        PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == 0);
    }
    ps_ui_set_theme_observer(NULL, NULL);
    ps_ui_set_action_observer(NULL, NULL);
    ps_system_section_set(PS_SYS_COUNT);
}

void check_rainbow_visible(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    lv_obj_t *pill = rainbow_pill(ps_shell_content());
    PS_CHECK(pill != NULL);
    if (pill)
        PS_CHECK(saturated_pixels_in(pill) >= 5);

    ps_ui_theme_toggle();
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    lv_obj_t *light_pill = rainbow_pill(ps_shell_content());
    PS_CHECK(light_pill != NULL);
    if (light_pill)
        PS_CHECK(saturated_pixels_in(light_pill) >= 5);

    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(4);
    lv_obj_update_layout(ps_ui_layer());
    lv_refr_now(lv_display_get_default());
    lv_obj_t *wizard_pill = rainbow_pill(ps_ui_layer());
    PS_CHECK(wizard_pill != NULL);
    if (wizard_pill) {
        lv_obj_scroll_to_view(wizard_pill, LV_ANIM_OFF);
        lv_obj_update_layout(ps_ui_layer());
        lv_refr_now(lv_display_get_default());
        PS_CHECK(saturated_pixels_in(wizard_pill) >= 5);
    }
    ps_wizard_close();
    lv_obj_clean(ps_ui_layer());
    ps_system_section_set(PS_SYS_COUNT);
}
