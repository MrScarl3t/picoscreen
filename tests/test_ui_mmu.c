#include "ps_ui_test_harness.h"

#if PS_TIER_ID >= 3
void check_spools_mmu(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *button;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.caps.flags |= PS_CAP_MMU | PS_CAP_AFC;
    model.toolheads = 2;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-spools-mmu", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Toolheads", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Path", false) != NULL);

    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_mmu_path_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Path status", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-mmu-path", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    button = test_ui_find_label_text(layer, "Close", false);
    PS_CHECK(button != NULL);
    if (button)
        lv_obj_send_event(lv_obj_get_parent(button), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_spool_editor_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Spool editor", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-spool-editor", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    button = test_ui_find_label_text(layer, "Cancel", false);
    PS_CHECK(button != NULL);
    if (button)
        lv_obj_send_event(lv_obj_get_parent(button), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}
#endif
