/* Exercises inventory sorter placement, callbacks, ordering and empty state. */
#include "ps_ui_test_harness.h"
#include "ui/screens/ps_spools_filter.h"

#if PS_TIER_ID >= 3
void check_task10_sorter(int32_t w, int32_t h) {
    static const char *const labels[] = {"ID", "Rem%", "Mat", "Color"};
    static const uint32_t expected[][3] = {{1, 2, 3}, {2, 3, 1}, {3, 1, 2}, {2, 1, 3}};
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.caps.flags |= PS_CAP_MMU;
    model.toolheads = 1;
    memset(&model.spools, 0, sizeof(model.spools));
    model.spools.enabled = true;
    model.spools.available = true;
    model.spools.spool_count = 3;
    for (uint32_t i = 0; i < 3; i++) {
        ps_spool *s = &model.spools.spools[i];
        s->id = i + 1;
        s->remaining_pct = (float)(i == 0 ? 10 : i == 1 ? 90 : 50);
        s->color_rgb = i == 0 ? 2 : i == 1 ? 1 : 3;
        strcpy(s->material, i == 0 ? "PETG" : i == 1 ? "TPU" : "ABS");
    }
    ps_spools_host_reset();
    ps_spools_host_set_sort(PS_SPOOLS_SORT_ID);
    ps_spools_filter_reset();
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 1);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    ps_ui_refresh_screen();
    for (int i = 0; i < 4; i++) {
        lv_obj_t *content = ps_shell_content();
        lv_obj_update_layout(content);
        lv_obj_t *mmu = test_ui_find_label_text(content, "MMU", false);
        lv_obj_t *label = test_ui_find_label_text(content, labels[i], false);
        PS_CHECK(mmu && label);
        if (!mmu || !label)
            break;
        lv_obj_t *button = lv_obj_get_parent(label);
        lv_obj_t *group = lv_obj_get_parent(button);
        lv_obj_t *toolbar = lv_obj_get_parent(group);
        PS_CHECK(lv_obj_get_parent(lv_obj_get_parent(mmu)) == toolbar);
        PS_CHECK(lv_obj_get_child_count(group) == 4);
        PS_CHECK(lv_obj_is_scrollable(toolbar));
        PS_CHECK(lv_obj_get_width(group) > 0);
        lv_area_t mmu_bounds, group_bounds, toolbar_bounds;
        lv_obj_get_coords(lv_obj_get_parent(mmu), &mmu_bounds);
        lv_obj_get_coords(group, &group_bounds);
        lv_obj_get_coords(toolbar, &toolbar_bounds);
        PS_CHECK(group_bounds.x1 > mmu_bounds.x2);
        PS_CHECK(group_bounds.y1 >= toolbar_bounds.y1 && group_bounds.y2 <= toolbar_bounds.y2);
        PS_CHECK(lv_obj_get_height(button) == ps_ui_m3_scale_px(30));
        lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
        PS_CHECK(ps_spools_host_sort() == (ps_spools_sort_mode)i);
        PS_CHECK(ps_spools_host_count() == 3);
        for (int j = 0; j < 3; j++) {
            const ps_spool_host_slot *slot = ps_spools_host_at((uint8_t)j);
            PS_CHECK(slot && slot->source_spool_id == expected[i][j]);
        }
    }
    lv_obj_update_layout(lv_screen_active());
    lv_refr_now(NULL);
    test_ui_dump_ppm("task10-sorter", w, h);
    model.spools.spool_count = 0;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 1);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    ps_ui_refresh_screen();
    PS_CHECK(ps_spools_host_count() == 0);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "No spools in Spoolman", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Color", false) != NULL);
    ps_spools_host_set_sort(PS_SPOOLS_SORT_ID);
    ps_spools_host_reset();
    ps_spools_filter_reset();
}
#endif
