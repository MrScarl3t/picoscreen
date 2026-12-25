#include "ps_ui_test_harness.h"

#if PS_TIER_ID >= 3
void capture_wizard(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_wizard_open());
    for (int step = 3; step <= 4; ++step) {
        ps_wizard_show_step(step);
        lv_obj_update_layout(lv_screen_active());
        lv_refr_now(NULL);
        test_ui_dump_ppm(step == 3 ? "wizard-step3" : "wizard-step4", w, h);
    }
    ps_wizard_close();
}
#endif

void check_wizard_render(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    if (ps_wizard_active())
        ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    PS_CHECK(!ps_wizard_active());
    PS_CHECK(ps_wizard_open());
    PS_CHECK(ps_wizard_active());
    PS_CHECK(ps_wizard_step() == 1);
    PS_CHECK(lv_obj_get_child_count(lv_layer_top()) > 0);
    ps_wizard_show_step(4);
    PS_CHECK(ps_wizard_step() == 4);
    lv_obj_t *ready = test_ui_find_label_text(ps_ui_layer(), "Moonraker ready", false);
    PS_CHECK(ready != NULL);
    if (ready)
        PS_CHECK(!effectively_visible(ready));
    lv_obj_t *theme_title = test_ui_find_label_text(ps_ui_layer(), "Theme & Appearance", false);
    PS_CHECK(theme_title != NULL && effectively_visible(theme_title));
    lv_obj_t *theme_label = test_ui_find_label_text(ps_ui_layer(), "Day (Light)", false);
    PS_CHECK(theme_label != NULL && effectively_visible(theme_label));
    if (theme_label)
        lv_obj_send_event(lv_obj_get_parent(theme_label), LV_EVENT_CLICKED, NULL);
    ps_wizard_close();
    lv_timer_handler();
    PS_CHECK(!ps_wizard_active());
    PS_CHECK(ps_wizard_open());
    for (int32_t step = 1; step <= 5; step++) {
        if (step > 1) {
            ps_wizard_show_step(step);
            PS_CHECK(ps_wizard_step() == step);
        }
        lv_refr_now(lv_display_get_default());
        char tag[32];
        snprintf(tag, sizeof(tag), "wizard-step%d", (int)step);
        test_ui_dump_ppm(tag, w, h);
        PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    }
    ps_wizard_close();
    PS_CHECK(!ps_wizard_active());
    PS_CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);

    PS_CHECK(ps_wizard_open());
    PS_CHECK(test_ui_find_label_text(ps_ui_layer(), "Welcome", false) != NULL);
    lv_refr_now(NULL);
    test_ui_dump_ppm("wizard-en-us", w, h);
    test_ui_click_label_button(ps_ui_layer(), "NL");
    test_ui_advance_ms(10);
    PS_CHECK(ps_ui_model_get()->language == 1);
    PS_CHECK(test_ui_find_label_text(ps_ui_layer(), "Welkom", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_ui_layer(), "Volgende", true) != NULL);
    lv_refr_now(NULL);
    test_ui_dump_ppm("wizard-nl-nl", w, h);
    PS_CHECK(strcmp(PS_TR(nav_home, 99), "Home") == 0);
    test_ui_click_label_button(ps_ui_layer(), "EN");
    test_ui_advance_ms(10);
    PS_CHECK(ps_ui_model_get()->language == 0);
    PS_CHECK(test_ui_find_label_text(ps_ui_layer(), "Welcome", false) != NULL);
    ps_wizard_close();
}
