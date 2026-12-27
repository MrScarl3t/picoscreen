#include "ps_ui_test_harness.h"

#include "m3_material_symbols_subset.h"

void check_scroll_preservation(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_t *content = ps_shell_content();
    lv_obj_update_layout(content);
    lv_obj_t *page = lv_obj_get_child(content, 2);
    lv_obj_t *scroll = find_vertical_scrollable(page);
    PS_CHECK(scroll != NULL);
    if (!scroll) {
        ps_system_section_set(PS_SYS_COUNT);
        return;
    }
    lv_obj_update_layout(scroll);
    PS_CHECK(lv_obj_get_scroll_bottom(scroll) > 40);
    lv_obj_scroll_to_y(scroll, 90, LV_ANIM_OFF);
    lv_obj_update_layout(scroll);
    int32_t before = lv_obj_get_scroll_y(scroll);
    PS_CHECK(before > 0);
    ps_ui_refresh_screen();
    lv_obj_update_layout(content);
    lv_obj_t *page2 = lv_obj_get_child(content, 2);
    lv_obj_t *scroll2 = find_vertical_scrollable(page2);
    PS_CHECK(scroll2 != NULL);
    if (scroll2) {
        int32_t after = lv_obj_get_scroll_y(scroll2);
        PS_CHECK(after > 0);
        PS_CHECK(after == before);
    }
    ps_ui_show_screen(PS_SCREEN_ID_home);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(content);
    lv_obj_t *page3 = lv_obj_get_child(content, 2);
    lv_obj_t *scroll3 = find_vertical_scrollable(page3);
    PS_CHECK(scroll3 != NULL);
    if (scroll3)
        PS_CHECK(lv_obj_get_scroll_y(scroll3) == before);
#if !PS_OEM_LOCK_DEV
    model = *ps_ui_model_get();
    model.dev_mode = true;
    ps_ui_set_model(&model);
    PS_CHECK(ps_ui_screen_eligible(PS_SCREEN_ID_dev));
    ps_ui_show_screen(PS_SCREEN_ID_dev);
    content = ps_shell_content();
    lv_obj_update_layout(content);
    lv_obj_t *dev_scroll = find_vertical_scrollable(lv_obj_get_child(content, 2));
    if (dev_scroll)
        lv_obj_scroll_to_y(dev_scroll, 10, LV_ANIM_OFF);
    model = *ps_ui_model_get();
    model.dev_mode = false;
    ps_ui_set_model(&model);
    PS_CHECK(!ps_ui_screen_eligible(PS_SCREEN_ID_dev));
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    content = ps_shell_content();
    lv_obj_update_layout(content);
    scroll3 = find_vertical_scrollable(lv_obj_get_child(content, 2));
    PS_CHECK(scroll3 != NULL);
    if (scroll3)
        PS_CHECK(lv_obj_get_scroll_y(scroll3) == before);
#endif
    PS_CHECK(ps_system_section_current() == PS_SYS_DISPLAY);
    ps_system_section_set(PS_SYS_COUNT);
}

static lv_obj_t *find_visible_image(lv_obj_t *obj, const void *src) {
    if (!obj || lv_obj_is_hidden(obj))
        return NULL;
    if (lv_obj_check_type(obj, &lv_image_class) && lv_image_get_src(obj) == src)
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_visible_image(lv_obj_get_child(obj, (int32_t)i), src);
        if (found)
            return found;
    }
    return NULL;
}

static void click_system_back(void) {
    lv_obj_t *reference = lv_image_create(lv_layer_top());
    bool applied = m3_material_symbol_apply(reference, M3_MATERIAL_SYMBOL_ARROW_BACK,
                                            ps_ui_m3_context()->density, lv_color_black());
    const void *src = applied ? lv_image_get_src(reference) : NULL;
    if (reference)
        lv_obj_delete(reference);
    lv_obj_t *glyph = src ? find_visible_image(ps_shell_content(), src) : NULL;
    PS_CHECK(glyph != NULL);
    if (!glyph)
        return;
    lv_obj_t *back = lv_obj_get_parent(glyph);
    PS_CHECK(lv_obj_is_clickable(back));
    lv_obj_send_event(back, LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(20);
}

void check_nav_return_stack(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_home, 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_system, PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_ui_nav_depth() == 0);

    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_RELIABILITY);
    test_ui_advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_RELIABILITY);
    PS_CHECK(ps_ui_nav_depth() == 1);
    click_system_back();
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_home);
    PS_CHECK(ps_ui_nav_depth() == 0);

    /* Empty stack keeps direct System subpage Back behavior. */
    ps_system_section_set(PS_SYS_RELIABILITY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    click_system_back();
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_SAFETY);

    /* Overflow drops oldest frames and retains the newest eight. */
    ps_ui_nav_reset();
    for (int32_t i = 0; i < 12; i++)
        ps_ui_nav_push(PS_SCREEN_ID_home, i);
    PS_CHECK(ps_ui_nav_depth() == 8);
    PS_CHECK(ps_ui_nav_back());
    PS_CHECK(ps_ui_screen_subtab(PS_SCREEN_ID_home) == 11);
    ps_ui_nav_reset();

#if PS_TIER_ID >= 3
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 1);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_system, PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *mmu = test_ui_find_label_text(ps_shell_content(), "MMU", false);
    PS_CHECK(mmu != NULL);
    if (mmu)
        lv_obj_send_event(lv_obj_get_parent(mmu), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_MMU);
    PS_CHECK(ps_ui_nav_depth() == 1);
    click_system_back();
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_spools);
    PS_CHECK(ps_ui_screen_subtab(PS_SCREEN_ID_spools) == 1);
    PS_CHECK(ps_ui_nav_depth() == 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 0);
#endif
    ps_ui_set_screen_subtab(PS_SCREEN_ID_home, 0);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
}
static void read_nav_tap(lv_indev_t *indev, lv_indev_data_t *data) {
    *data = *(const lv_indev_data_t *)lv_indev_get_user_data(indev);
}

/* Exercise the 90 ms QA press through LVGL with the display already awake.
 * The Spools tab shifts the Print target between build tiers. */
void check_print_tap(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.dev_mode = true;
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_refr_now(NULL);
    lv_obj_t *label = test_ui_find_label_text(lv_screen_active(), "Print", false);
    PS_CHECK(label != NULL);
    if (!label)
        return;
    lv_area_t target;
    lv_obj_get_coords(lv_obj_get_parent(label), &target);
    lv_indev_data_t tap = {.state = LV_INDEV_STATE_PRESSED};
    tap.point.x = (target.x1 + target.x2) / 2;
    tap.point.y = (target.y1 + target.y2) / 2;
    lv_indev_t *pointer = lv_indev_create();
    lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
    lv_indev_set_mode(pointer, LV_INDEV_MODE_EVENT);
    lv_indev_set_user_data(pointer, &tap);
    lv_indev_set_read_cb(pointer, read_nav_tap);
    lv_indev_read(pointer);
    test_ui_advance_ms(90);
    tap.state = LV_INDEV_STATE_RELEASED;
    lv_indev_read(pointer);
    lv_indev_delete(pointer);
    test_ui_advance_ms(20);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_print);
}
