#include "ps_ui_test_harness.h"

static lv_obj_t *find_named_file_card(lv_obj_t *content, const char *name,
                                      uint32_t expected_children) {
    lv_obj_t *label = test_ui_find_label_text(content, name, true);
    lv_obj_t *obj = label;
    if (!label)
        return NULL;
    while (obj) {
        lv_obj_t *parent = lv_obj_get_parent(obj);
        if (parent && lv_obj_get_child_count(parent) == expected_children)
            return obj;
        obj = parent;
    }
    return NULL;
}

int file_card_rows(lv_obj_t *content, const char *const *names, uint32_t count, int32_t *card_width,
                   int32_t *container_width) {
    int32_t ys[PS_UI_FILES_MAX];
    int rows = 0;
    int32_t first_width = 0;
    lv_area_t area;
    lv_obj_get_coords(content, &area);
    int32_t width = area.x2 - area.x1 + 1;
    for (uint32_t i = 0; i < count && i < PS_UI_FILES_MAX; i++) {
        lv_obj_t *card = find_named_file_card(content, names[i], count);
        PS_CHECK(card != NULL);
        if (!card)
            continue;
        lv_obj_get_coords(card, &area);
        int32_t card_w = area.x2 - area.x1 + 1;
        if (i == 0)
            first_width = card_w;
        else
            PS_CHECK(near_int(card_w, first_width, 3));
        bool seen = false;
        for (int r = 0; r < rows; r++) {
            int32_t diff = ys[r] - area.y1;
            if (diff < 0)
                diff = -diff;
            if (diff <= 2) {
                seen = true;
                break;
            }
        }
        if (!seen && rows < PS_UI_FILES_MAX)
            ys[rows++] = area.y1;
    }
    if (card_width)
        *card_width = first_width;
    if (container_width)
        *container_width = width > 0 ? width : 1;
    return rows;
}

void check_print_header_row(lv_obj_t *content) {
    lv_obj_t *files = test_ui_find_label_text(content, "Files", false);
    lv_obj_t *sort = test_ui_find_label_text(content, "Newest", true);
    lv_obj_t *search = test_ui_find_label_text(content, "Search", false);
    PS_CHECK(files != NULL);
    PS_CHECK(sort != NULL);
    PS_CHECK(search != NULL);
    if (files && sort && search) {
        lv_area_t a;
        lv_area_t b;
        lv_area_t c;
        lv_obj_get_coords(lv_obj_get_parent(files), &a);
        lv_obj_get_coords(lv_obj_get_parent(sort), &b);
        lv_obj_get_coords(lv_obj_get_parent(search), &c);
        int32_t ay = (a.y1 + a.y2) / 2;
        int32_t by = (b.y1 + b.y2) / 2;
        int32_t cy = (c.y1 + c.y2) / 2;
        int32_t ab = ay > by ? ay - by : by - ay;
        int32_t ac = ay > cy ? ay - cy : cy - ay;
        PS_CHECK(ab <= 6);
        PS_CHECK(ac <= 6);
        const char *sort_text = lv_label_get_text(sort);
        PS_CHECK(sort_text != NULL && strcmp(sort_text, "Newest " LV_SYMBOL_DOWN) == 0);
        lv_obj_t *sort_btn = lv_obj_get_parent(sort);
        lv_area_t lb;
        lv_area_t bb;
        lv_obj_get_coords(sort, &lb);
        lv_obj_get_coords(sort_btn, &bb);
        int32_t lw = lb.x2 - lb.x1 + 1;
        int32_t lh = lb.y2 - lb.y1 + 1;
        int32_t bh = bb.y2 - bb.y1 + 1;
        const lv_font_t *font = lv_obj_get_style_text_font(sort, LV_PART_MAIN);
        lv_point_t ts = {0, 0};
        lv_text_get_size(&ts, sort_text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        PS_CHECK(ts.x > 0 && ts.y > 0);
        PS_CHECK(ts.x <= lw && ts.y <= lh + 2);
        PS_CHECK(lh <= ts.y + 2 && lh < bh);
        PS_CHECK(lb.x1 >= bb.x1 && lb.x2 <= bb.x2 && lb.y1 >= bb.y1 && lb.y2 <= bb.y2);
    }
    PS_CHECK(test_ui_find_label_text(content, "List", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "2x2", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "4x2", false) == NULL);
}

lv_obj_t *build_print_files_view(const ps_ui_model *model, int32_t w, int32_t h, const char *tag) {
    lv_obj_t *content;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    lv_refr_now(lv_display_get_default());
    if (tag)
        test_ui_dump_ppm(tag, w, h);
    return content;
}

void check_print_header_sort_layout(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    mock_flat_files(&model, 9);
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_print_folders_sync(&model);
    lv_obj_t *content = build_print_files_view(&model, w, h, "print-files-scrollbar");
    check_print_header_row(content);
    lv_obj_t *card = find_named_file_card(content, "print 1", model.file_count);
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_t *grid = lv_obj_get_parent(card);
        lv_area_t horizontal;
        lv_area_t vertical;
        lv_obj_get_scrollbar_area(grid, &horizontal, &vertical);
        PS_CHECK(vertical.x1 <= vertical.x2);
        for (uint32_t i = 0; i < lv_obj_get_child_count(grid); i++) {
            lv_area_t tile;
            lv_obj_get_coords(lv_obj_get_child(grid, i), &tile);
            PS_CHECK(tile.x2 < vertical.x1);
        }
    }
}
