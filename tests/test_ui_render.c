#include "ps_ui_test_harness.h"

void render_dev_view(int32_t w, int32_t h) {
#if !PS_OEM_LOCK_DEV
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.dev_mode = true;
    model.active_screen = PS_SCREEN_ID_dev;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_dev);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("dev", w, h);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_dev);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
#else
    (void)w;
    (void)h;
#endif
}

void render_view(int32_t screen, bool printing, bool modal, m3e_mode_t theme, const char *tag) {
    ps_ui_model model;
    test_ui_fill_live(&model, printing, true);
    model.theme = theme;
    model.active_screen = screen;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(screen);
    if (modal)
        ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 215);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm(tag, lv_display_get_horizontal_resolution(NULL),
                     lv_display_get_vertical_resolution(NULL));
    PS_CHECK(test_ui_distinct_colors(lv_display_get_horizontal_resolution(NULL),
                                     lv_display_get_vertical_resolution(NULL)) >= 3);
    if (theme == M3E_MODE_LIGHT) {
        PS_CHECK(dominant_is_light(lv_display_get_horizontal_resolution(NULL),
                                   lv_display_get_vertical_resolution(NULL)));
    }
}

static uint32_t preview_pixels(lv_obj_t *preview) {
    lv_refr_now(NULL);
    return test_ui_region_hash(preview);
}

void check_print_preview(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, true, true);
    model.active_screen = PS_SCREEN_ID_print;
    model.animations = true;
    model.motion_level = 2;
    model.snap.progress = 0;
    model.layer = 0;
    model.layers = 200;
    model.current_thumbnail[0] = '\0';
#if PS_THUMB_SLOTS > 0
    char image[8192];
    size_t length = 0;
    const char key[] = "test-print-preview";
    PS_CHECK(ps_fixture_read("thumb_alpha.png", image, sizeof(image), &length));
    PS_CHECK(ps_thumb_cache_put_png(ps_ui_thumb_cache(), key, (const uint8_t *)image, length) ==
             PS_OK);
#endif
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_refr_now(NULL);
    test_ui_dump_ppm("print-layer-start", w, h);
#if PS_THUMB_SLOTS > 0
    memcpy(model.current_thumbnail, key, sizeof(key));
#endif
    lv_obj_t *preview = ps_ui_print_preview(lv_screen_active(), &model, 54);
    PS_CHECK(preview != NULL);
    if (!preview)
        return;
    lv_obj_center(preview);
#if PS_THUMB_SLOTS > 0
    PS_CHECK(lv_obj_check_type(lv_obj_get_child(preview, 0), &lv_image_class));
#endif
    uint32_t start = preview_pixels(preview);
    lv_subject_set_int(ps_subj_layer, 100);
    test_ui_advance_ms(950);
    uint32_t halfway = preview_pixels(preview);
    ps_ui_set_display_dark(true);
    lv_subject_set_int(ps_subj_layer, 200);
    test_ui_advance_ms(950);
    PS_CHECK(preview_pixels(preview) == halfway);
    ps_ui_set_display_dark(false);
    test_ui_advance_ms(950);
    uint32_t done = preview_pixels(preview);
#if PS_TIER_ID >= 3
    PS_CHECK(start != halfway && halfway != done);
#else
    PS_CHECK(start == halfway && halfway == done);
#endif
    lv_obj_delete(preview);

    for (int level = 0; level <= 2; ++level) {
        model.motion_level = level;
        model.animations = level != 2;
        model.layer = 100;
        model.current_thumbnail[0] = '\0';
        ps_ui_set_model(&model);
        preview = ps_ui_print_preview(lv_screen_active(), &model, 54);
        PS_CHECK(preview && !lv_obj_check_type(lv_obj_get_child(preview, 0), &lv_image_class));
        if (!preview)
            return;
        lv_obj_center(preview);
        uint32_t static_hash = preview_pixels(preview);
        lv_subject_set_int(ps_subj_layer, 200);
        test_ui_advance_ms(200);
        PS_CHECK(preview_pixels(preview) == static_hash);
        lv_obj_delete(preview);
    }
    lv_refr_now(NULL);
    test_ui_dump_ppm("print-layer-static-fallback", w, h);
}

#if PS_TIER_ID >= 3
void render_wave2_views(int32_t w, int32_t h) {
    if (!test_ui_render_enabled() ||
        !((w == 800 && h == 480) || (w == 532 && h == 300) || (w == 480 && h == 320)))
        return;
    int32_t original_scale = m3e_tokens_scale_pct();
    if (w == 800) {
        m3e_tokens_set_scale_pct(124);
        ps_ui_refresh_screen();
    }
    test_ui_render_system_pages(w, h);
    ps_wizard_open();
    lv_refr_now(NULL);
    test_ui_dump_ppm("wizard-wave2", w, h);
    ps_wizard_close();
    if (w == 800) {
        static const struct {
            int32_t screen;
            const char *tag;
        } views[] = {{PS_SCREEN_ID_system, "system-124"},
                     {PS_SCREEN_ID_print, "print-files-124"},
                     {PS_SCREEN_ID_spools, "spools-124"},
                     {PS_SCREEN_ID_console, "console-124"}};
        for (size_t i = 0; i < sizeof(views) / sizeof(views[0]); ++i) {
            ps_ui_show_screen(views[i].screen);
            lv_refr_now(NULL);
            test_ui_dump_ppm(views[i].tag, w, h);
        }
    }
    m3e_tokens_set_scale_pct(original_scale);
}
#endif
