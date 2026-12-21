#include "m3e/m3e_motion.h"
#include "ps_ui_test_harness.h"

static void check_unclipped(lv_obj_t *obj, lv_obj_t *through) {
    lv_area_t bounds;
    lv_obj_get_coords(obj, &bounds);
    for (lv_obj_t *p = lv_obj_get_parent(obj); p; p = lv_obj_get_parent(p)) {
        lv_area_t outer;
        lv_obj_get_coords(p, &outer);
        PS_CHECK(bounds.x1 >= outer.x1 && bounds.x2 <= outer.x2);
        PS_CHECK(bounds.y1 >= outer.y1 && bounds.y2 <= outer.y2);
        if (p == through)
            break;
    }
}

static void check_tab_transition(ps_ui_model *model) {
    static const char *labels[] = {"First", "Second"};
    model->animations = true;
    model->motion_level = 0;
    ps_ui_set_model(model);
    lv_obj_t *bar = ps_ui_segment(lv_screen_active(), labels, 2, 0, NULL);
    lv_obj_t *first = lv_obj_get_child(bar, 0);
    lv_obj_t *second = lv_obj_get_child(bar, 1);
    ps_ui_segment_select(bar, 0, 1);
    PS_CHECK(!lv_obj_has_state(first, LV_STATE_CHECKED));
    PS_CHECK(lv_obj_has_state(second, LV_STATE_CHECKED));
    PS_CHECK(lv_obj_get_style_bg_opa(second, LV_PART_MAIN) == LV_OPA_COVER);
    model->motion_level = 2;
    ps_ui_set_model(model);
    ps_ui_segment_select(bar, 1, 0);
    bool animated = m3e_motion_mode() != M3E_MOTION_OFF;
    PS_CHECK(lv_obj_has_state(first, LV_STATE_CHECKED));
    PS_CHECK(lv_obj_get_style_bg_opa(first, LV_PART_MAIN) ==
             (animated ? LV_OPA_TRANSP : LV_OPA_COVER));
    test_ui_advance_ms(400);
    PS_CHECK(lv_obj_get_style_bg_opa(first, LV_PART_MAIN) == LV_OPA_COVER);
    model->animations = false;
    ps_ui_set_model(model);
    ps_ui_segment_select(bar, 0, 1);
    PS_CHECK(lv_obj_get_style_bg_opa(second, LV_PART_MAIN) == LV_OPA_COVER);
    lv_obj_delete(bar);
}

void check_history_and_motion(int32_t w, int32_t h) {
    static const char *const statuses[] = {"cancelled", "completed", "failed", "error",
                                           "interrupted"};
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    model.history_count = sizeof(statuses) / sizeof(statuses[0]);
    for (uint8_t i = 0; i < model.history_count; ++i) {
        ps_ui_history_item *item = &model.history[i];
        snprintf(item->status, sizeof(item->status), "%s", statuses[i]);
        snprintf(item->name, sizeof(item->name), "long-print-name-0.12mm-%u.gcode", (unsigned)i);
    }
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_print_show_tab(PS_PRINT_TAB_QUEUE);
    lv_refr_now(NULL);
    test_ui_dump_ppm("queue-history", w, h);
    lv_obj_t *position = test_ui_find_label_text(ps_shell_content(), "1", false);
    PS_CHECK(position != NULL);
    if (position)
        check_unclipped(position, NULL);
    for (uint8_t i = 0; i < model.history_count; ++i) {
        lv_obj_t *chip = test_ui_find_label_text(ps_shell_content(), statuses[i], false);
        PS_CHECK(chip != NULL);
        if (!chip)
            continue;
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(chip));
        check_unclipped(chip, card);
        PS_CHECK(lv_obj_get_height(card) <= lv_obj_get_height(lv_obj_get_parent(card)));
        lv_obj_scroll_to_view(card, LV_ANIM_OFF);
        lv_obj_update_layout(chip);
        check_unclipped(card, NULL);
    }
    ps_print_show_tab(PS_PRINT_TAB_FILES);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    ps_modal_motion(ps_ui_layer(), ps_ui_ctx_get());
    lv_refr_now(NULL);
    test_ui_dump_ppm("move-home", w, h);
    static const char *const controls[] = {"1 mm", "Home X", "Extrude 10", "Retract 10",
                                           "Motors off"};
    for (size_t i = 0; i < sizeof(controls) / sizeof(controls[0]); ++i) {
        lv_obj_t *label = test_ui_find_label_text(ps_ui_layer(), controls[i], false);
        PS_CHECK(label != NULL);
        if (label)
            check_unclipped(lv_obj_get_parent(label), NULL);
    }
    lv_obj_clean(ps_ui_layer());
    if (w == 532 && h == 300 && !getenv("PS_UI_CAPTURE_THEME"))
        check_tab_transition(&model);
}

void check_shared_styles_reinit(void) {
    for (unsigned cycle = 0; cycle < 2; cycle++) {
        lv_init();
        lv_display_t *display = lv_display_create(64, 64);
        PS_CHECK(display != NULL);
        if (display) {
            lv_obj_t *box = lv_obj_create(lv_display_get_screen_active(display));
            lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
            lv_obj_set_style_pad_all(box, 12, 0);
            ps_ui_transparent(box);
            PS_CHECK(lv_obj_get_style_bg_opa(box, LV_PART_MAIN) == LV_OPA_TRANSP);
            PS_CHECK(lv_obj_get_style_pad_left(box, LV_PART_MAIN) == 0);

            lv_obj_t *label = lv_label_create(box);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
            ps_ui_single_line(label);
            PS_CHECK(lv_obj_get_style_text_align(label, LV_PART_MAIN) == LV_TEXT_ALIGN_LEFT);
            ps_ui_fit(label);
            PS_CHECK(lv_label_get_long_mode(label) == LV_LABEL_LONG_DOT);
            lv_display_delete(display);
        }
        lv_deinit();
    }
}
