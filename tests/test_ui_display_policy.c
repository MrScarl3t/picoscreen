#include "ps_ui_test_harness.h"

static lv_obj_t *slider_under_label(lv_obj_t *root, const char *label_prefix) {
    lv_obj_t *label = test_ui_find_label_text(root, label_prefix, true);
    lv_obj_t *sliders[2] = {0};
    int count = 0;
    if (label)
        collect_sliders(lv_obj_get_parent(label), sliders, &count, 2);
    return count == 1 ? sliders[0] : NULL;
}

void check_display_policy_locks(void) {
    const char *text = "[policy]\nallow_theme_edit = false\n"
                       "allow_terminal = false\n"
                       "lock_settings = display_rotate, backlight\n";
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    PS_CHECK(ps_policy_parse(text, strlen(text)) == PS_OK);
    PS_CHECK(!ps_ui_screen_eligible(PS_SCREEN_ID_console));
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *content = ps_shell_content();

    PS_CHECK(segment_disabled_state(content, "Dark") == 1);
    PS_CHECK(segment_disabled_state(content, "Essential") == 1);
    PS_CHECK(segment_disabled_state(content, "Geometric") == 1);
    PS_CHECK(segment_disabled_state(content, "90°") == 1);
    lv_obj_t *backlight = slider_under_label(content, "Backlight (");
    PS_CHECK(backlight && lv_obj_has_state(backlight, LV_STATE_DISABLED));
    lv_obj_t *seed = find_rainbow_button(content);
    PS_CHECK(seed && lv_obj_has_state(seed, LV_STATE_DISABLED));
    uint32_t seed_before = ps_ui_model_get()->seed;
    size_t layer_before = lv_obj_get_child_count(ps_ui_layer());
    if (seed)
        lv_obj_send_event(seed, LV_EVENT_CLICKED, NULL);
    PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == layer_before);
    PS_CHECK(ps_ui_model_get()->seed == seed_before);
    PS_CHECK(segment_disabled_state(content, "2x2") == 0);
    PS_CHECK(segment_disabled_state(content, "Black screen") == 0);
    lv_obj_t *cal = test_ui_find_label_text(content, "Calibrate touch", false);
    PS_CHECK(cal && !lv_obj_has_state(lv_obj_get_parent(cal), LV_STATE_DISABLED));
    PS_CHECK(test_ui_find_label_text(content, "Locked controls are managed by OEM policy.",
                                     false) != NULL);

    ps_policy_reset();
    PS_CHECK(ps_ui_screen_eligible(PS_SCREEN_ID_console));
    PS_CHECK(!ps_ui_screen_eligible(PS_SCREEN_ID_COUNT));
#if PS_TIER_ID >= 3
    model.caps.flags &= ~(PS_CAP_MMU | PS_CAP_SPOOLMAN);
    ps_ui_set_model(&model);
    PS_CHECK(ps_ui_screen_eligible(PS_SCREEN_ID_spools));
#else
    PS_CHECK(ps_ui_screen_eligible(PS_SCREEN_ID_print));
#endif
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(segment_disabled_state(content, "Dark") == 0);
    PS_CHECK(segment_disabled_state(content, "90°") == 0);
    backlight = slider_under_label(content, "Backlight (");
    PS_CHECK(backlight && !lv_obj_has_state(backlight, LV_STATE_DISABLED));
    PS_CHECK(test_ui_find_label_text(content, "Locked controls are managed by OEM policy.",
                                     false) == NULL);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
}
