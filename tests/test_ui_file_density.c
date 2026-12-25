#include "ps_ui_test_harness.h"

void check_m21_print_gating_density(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model off;
    ps_ui_model empty_queue;
    ps_ui_model layout_model;
    lv_obj_t *content;
    int32_t card_w = 0;
    int32_t container_w = 1;
    int rows;
    int pct_auto = 0;
    int pct_2x2 = 0;
    int pct_4x2 = 0;
    ps_print_grid grid;
    ps_print_geometry geo;
    static const char *const names5[] = {"print 1", "print 2", "print 3", "print 4", "print 5"};

    test_ui_fill_live(&model, false, true);
    mock_flat_files(&model, 5);
    model.file_layout = PS_PRINT_LAYOUT_AUTO;
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_print_folders_sync(&model);
    content = build_print_files_view(&model, w, h, NULL);
    check_print_header_row(content);
    PS_CHECK(test_ui_find_label_text(content, "Queue & History", false) != NULL);
    PS_CHECK(test_ui_count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Print", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Delete", false) == 0);
    PS_CHECK(test_ui_find_label_text(content, "print_1.gcode", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "print 1", false) != NULL);

    grid = ps_print_current_grid();
    PS_CHECK(!grid.list && grid.cols == 3 && grid.rows == 2);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 2);
    pct_auto = card_w * 100 / container_w;
    PS_CHECK(pct_auto >= 26 && pct_auto <= 38);

    /* Active search shows the query in the pill plus a quick-clear button. */
    ps_print_set_query("box");
    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "box", false) != NULL);
    lv_obj_t *clear_label = test_ui_find_label_text(content, LV_SYMBOL_CLOSE, false);
    PS_CHECK(clear_label != NULL);
    if (clear_label)
        lv_obj_send_event(lv_obj_get_parent(clear_label), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(1);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(ps_print_query()[0] == '\0');
    PS_CHECK(test_ui_find_label_text(content, "Search", false) != NULL);

    off = model;
    off.caps.flags &= ~PS_CAP_JOB_QUEUE;
    off.modules &= ~(1u << PS_MODULE_JOB_QUEUE);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    content = build_print_files_view(&off, w, h, NULL);
    check_print_header_row(content);
    PS_CHECK(!ps_ui_queue_available(ps_ui_model_get()));
    PS_CHECK(test_ui_find_label_text(content, "History", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Queue & History", false) == NULL);
    PS_CHECK(test_ui_count_label_text(content, "+ Queue", false) == 0);
    ps_print_show_tab(PS_PRINT_TAB_QUEUE);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "Start Next", false) == NULL);

    empty_queue = model;
    empty_queue.queue_count = 0;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_QUEUE);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &empty_queue);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    lv_obj_t *start = test_ui_find_label_text(content, "Start Next", false);
    PS_CHECK(start != NULL);
    if (start)
        PS_CHECK(lv_obj_has_state(lv_obj_get_parent(start), LV_STATE_DISABLED));

    /* Explicit list layout keeps full-width rows. */
    layout_model = model;
    layout_model.file_layout = PS_PRINT_LAYOUT_LIST;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_print_folders_sync(&layout_model);
    content = build_print_files_view(&layout_model, w, h, "m21-print-list");
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    grid = ps_print_current_grid();
    PS_CHECK(grid.list && grid.cols == 1);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 5);
    PS_CHECK(card_w * 100 / container_w >= 85);

    /* Explicit 2x2 layout. */
    layout_model.file_layout = PS_PRINT_LAYOUT_2X2;
    ps_print_folders_sync(&layout_model);
    content = build_print_files_view(&layout_model, w, h, "m21-print-2x2");
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    grid = ps_print_current_grid();
    PS_CHECK(!grid.list && grid.cols == 2 && grid.rows == 2);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 3);
    pct_2x2 = card_w * 100 / container_w;
    PS_CHECK(pct_2x2 >= 38 && pct_2x2 <= 53);

    /* Explicit 4x2 layout. */
    layout_model.file_layout = PS_PRINT_LAYOUT_4X2;
    ps_print_folders_sync(&layout_model);
    content = build_print_files_view(&layout_model, w, h, "m21-print-4x2");
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    grid = ps_print_current_grid();
    PS_CHECK(!grid.list && grid.cols == 4 && grid.rows == 2);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 2);
    pct_4x2 = card_w * 100 / container_w;
    PS_CHECK(pct_4x2 >= 17 && pct_4x2 <= 29);
    PS_CHECK(pct_4x2 < pct_2x2);

    /* Auto-fit grid picks columns/rows from the display dimensions. */
    grid = ps_print_grid_resolve(800, 480, PS_PRINT_LAYOUT_AUTO);
    PS_CHECK(!grid.list && grid.cols == 3 && grid.rows == 2);
    grid = ps_print_grid_resolve(480, 800, PS_PRINT_LAYOUT_AUTO);
    PS_CHECK(!grid.list && grid.cols == 2 && grid.rows == 3);
    grid = ps_print_grid_resolve(532, 300, PS_PRINT_LAYOUT_AUTO);
    PS_CHECK(!grid.list && grid.cols == 3 && grid.rows == 2);

    grid = ps_print_grid_resolve(532, 300, PS_PRINT_LAYOUT_AUTO);
    geo = ps_print_grid_geometry(&grid, 438, 212, true);
    PS_CHECK(geo.tile_w == (438 - geo.gap * 2) / 3);
    PS_CHECK(geo.tile_h == (212 - geo.gap) / 2);
    PS_CHECK(geo.tile_w * 3 + geo.gap * 2 <= 438);
    PS_CHECK(geo.tile_h * 2 + geo.gap <= 212);
    PS_CHECK(geo.thumb_w * 100 >= geo.tile_w * 92);
    PS_CHECK(geo.thumb_w * 100 <= geo.tile_w * 96);
    PS_CHECK(geo.thumb_h * 100 >= geo.tile_h * 92);
    PS_CHECK(geo.thumb_h * 100 <= geo.tile_h * 96);

    /* Restore default auto layout and clean Print state for following checks. */
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    model.file_layout = PS_PRINT_LAYOUT_AUTO;
    ps_print_folders_sync(&model);
    content = build_print_files_view(&model, w, h, NULL);
    PS_CHECK(ps_print_current_grid().cols == 3);
    (void)content;
    lv_obj_clean(lv_layer_top());
}

void check_print_layout_control_table(void) {
    ps_ui_model model;
    const char *labels[] = {"File Browser Layout", "Auto", "List", "2x2", "4x2"};
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.file_layout = PS_PRINT_LAYOUT_2X2;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *content = ps_shell_content();
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
        PS_CHECK(test_ui_find_label_text(content, labels[i], false) != NULL);
    lv_obj_t *chip = test_ui_find_label_text(content, "2x2", false);
    if (chip)
        PS_CHECK(lv_obj_has_state(lv_obj_get_parent(chip), LV_STATE_CHECKED));
    lv_obj_t *twobytwo_label = test_ui_find_label_text(content, "2x2", false);
    PS_CHECK(twobytwo_label != NULL);
    lv_obj_t *layout_seg =
        twobytwo_label ? lv_obj_get_parent(lv_obj_get_parent(twobytwo_label)) : NULL;
    lv_obj_t *auto_chip = layout_seg ? lv_obj_get_child(layout_seg, 0) : NULL;
    lv_obj_t *twobytwo_chip = layout_seg ? lv_obj_get_child(layout_seg, 2) : NULL;
    PS_CHECK(auto_chip != NULL);
    PS_CHECK(twobytwo_chip != NULL);
    if (auto_chip)
        lv_obj_send_event(auto_chip, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(content);
    PS_CHECK(ps_ui_model_get()->file_layout == PS_PRINT_LAYOUT_AUTO);
    if (auto_chip)
        PS_CHECK(lv_obj_has_state(auto_chip, LV_STATE_CHECKED));
    if (twobytwo_chip)
        PS_CHECK(!lv_obj_has_state(twobytwo_chip, LV_STATE_CHECKED));
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
}
