#include "ps_ui_test_harness.h"

static void append_entry(ps_ui_model *model, bool repeat) {
    model->console_seq++;
    if (model->console_count == PS_UI_CONSOLE_LINES) {
        memmove(model->console, model->console + 1,
                (PS_UI_CONSOLE_LINES - 1) * sizeof(model->console[0]));
    } else {
        model->console_count++;
    }
    char *line = model->console[model->console_count - 1];
    if (repeat) {
        memcpy(line, model->console[model->console_count - 2], sizeof(model->console[0]));
    } else {
        snprintf(line, sizeof(model->console[0]), "Response %02u: %s", (unsigned)model->console_seq,
                 model->console_seq % 2 == 0
                     ? "Temperature report\nBed: ready\nHotend: ready\nCooling: ready"
                     : "OK\nCommand completed\nReady");
    }
}

static lv_obj_t *find_entry(lv_obj_t *box, unsigned sequence) {
    char prefix[24];
    snprintf(prefix, sizeof(prefix), "Response %02u:", sequence);
    return test_ui_find_label_text(box, prefix, true);
}

static int32_t entry_offset(lv_obj_t *box, lv_obj_t *entry) {
    lv_area_t viewport, row;
    lv_obj_get_content_coords(box, &viewport);
    lv_obj_get_coords(entry, &row);
    return row.y1 - viewport.y1;
}

static void check_manual_anchor(ps_ui_model *model, lv_obj_t *box, unsigned sequence, bool repeat) {
    lv_obj_t *entry = find_entry(box, sequence);
    PS_CHECK(entry != NULL);
    if (!entry)
        return;

    lv_obj_scroll_to_y(box, lv_obj_get_scroll_y(box) + entry_offset(box, entry) + 3, LV_ANIM_OFF);
    int32_t offset = entry_offset(box, entry);
    PS_CHECK(offset == -3);

    append_entry(model, repeat);
    ps_ui_set_model(model);
    lv_obj_update_layout(box);

    entry = find_entry(box, sequence);
    PS_CHECK(entry && entry_offset(box, entry) == offset);
}

static void check_direction_control(const ps_ui_model *terminal) {
    ps_ui_model model = *terminal;
    setting_capture capture = {0};
    model.active_screen = PS_SCREEN_ID_system;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    ps_system_section_set(PS_SYS_DISPLAY);
    ps_ui_refresh_screen();
    lv_obj_t *content = ps_shell_content();
    lv_obj_t *label = test_ui_find_label_text(content, "Top to bottom", false);
    PS_CHECK(label && lv_obj_has_state(lv_obj_get_parent(label), LV_STATE_CHECKED));
    PS_CHECK(test_ui_find_label_text(content, "Terminal direction", false) != NULL);

    ps_ui_set_setting_observer(capture_setting, &capture);
    test_ui_click_label_button(content, "Bottom to top");
    PS_CHECK(capture.calls == 1 && capture.kind == PS_UI_SETTING_CONSOLE_DIRECTION);
    PS_CHECK(capture.value == PS_CONSOLE_BOTTOM_TO_TOP);
    PS_CHECK(ps_ui_model_get()->console_direction == PS_CONSOLE_BOTTOM_TO_TOP);
    ps_ui_set_setting_observer(NULL, NULL);
    ps_system_section_set(PS_SYS_COUNT);
}

void check_console_terminal(int32_t w, int32_t h, ps_ui_m3_mode_t theme) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_console;
    model.theme = theme;
    model.console_count = 0;
    model.console_seq = 0;
    model.console_direction = PS_CONSOLE_TOP_TO_BOTTOM;
    for (unsigned i = 0; i < PS_UI_CONSOLE_LINES; i++)
        append_entry(&model, false);

    lv_obj_clean(lv_layer_top());
    check_direction_control(&model);
    ps_ui_build(lv_screen_active(), &model);
    ps_console_show_tab(0);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_t *content = ps_shell_content();
    lv_obj_update_layout(content);

    lv_obj_t *oldest = find_entry(content, 1);
    lv_obj_t *latest = find_entry(content, 24);
    PS_CHECK(oldest != NULL && latest != NULL);
    if (!oldest || !latest)
        return;
    lv_obj_t *box = lv_obj_get_parent(oldest);
    PS_CHECK(lv_obj_get_child_count(box) == PS_UI_CONSOLE_LINES);
    PS_CHECK(lv_obj_get_child(box, 0) == oldest && lv_obj_get_child(box, -1) == latest);
    PS_CHECK(lv_obj_get_scroll_top(box) > 0 && lv_obj_get_scroll_bottom(box) == 0);
    lv_obj_t *input = test_ui_find_textarea(content);
    PS_CHECK(input != NULL);
    if (input) {
        lv_area_t viewport, field, slot;
        lv_obj_get_coords(box, &viewport);
        lv_obj_get_coords(input, &field);
        lv_obj_get_content_coords(content, &slot);
        PS_CHECK(viewport.x1 >= slot.x1 && viewport.x2 <= slot.x2);
        PS_CHECK(viewport.y1 >= slot.y1 && viewport.y2 < field.y1 && field.y2 <= slot.y2);
    }
    lv_refr_now(NULL);
    uint32_t chronological = test_ui_region_hash(box);
    test_ui_dump_ppm("console-top-to-bottom", w, h);

    int32_t log_height = lv_obj_get_height(box);
    test_ui_click_label_button(content, LV_SYMBOL_KEYBOARD);
    lv_obj_update_layout(content);
    PS_CHECK(lv_obj_get_height(box) > 0 && lv_obj_get_height(box) < log_height);
    PS_CHECK(lv_obj_get_scroll_bottom(box) == 0);
    test_ui_click_label_button(content, LV_SYMBOL_KEYBOARD);
    lv_obj_update_layout(content);
    PS_CHECK(lv_obj_get_height(box) == log_height && lv_obj_get_scroll_bottom(box) == 0);

    test_ui_click_label_button(content, "Auto-scroll: On");
    check_manual_anchor(&model, box, 5, true);
    PS_CHECK(strcmp(lv_label_get_text(lv_obj_get_child(box, -1)),
                    lv_label_get_text(lv_obj_get_child(box, -2))) == 0);
    test_ui_click_label_button(content, "Auto-scroll: Off");
    PS_CHECK(lv_obj_get_scroll_bottom(box) == 0);

    model.console_direction = PS_CONSOLE_BOTTOM_TO_TOP;
    ps_ui_set_model(&model);
    lv_obj_update_layout(content);
    PS_CHECK(lv_obj_get_scroll_y(box) == 0);
    PS_CHECK(lv_obj_get_child(box, 0) == find_entry(box, 24));
    PS_CHECK(lv_obj_get_child(box, -1) == find_entry(box, 2));
    lv_refr_now(NULL);
    PS_CHECK(test_ui_region_hash(box) != chronological);
    test_ui_dump_ppm("console-bottom-to-top", w, h);

    test_ui_click_label_button(content, "Auto-scroll: On");
    check_manual_anchor(&model, box, 20, false);
    PS_CHECK(lv_obj_get_child(box, 0) == find_entry(box, 26));
    test_ui_click_label_button(content, "Auto-scroll: Off");
    PS_CHECK(lv_obj_get_scroll_y(box) == 0);

    test_ui_click_label_button(content, "Clear");
    PS_CHECK(find_entry(box, 26) == NULL);
    append_entry(&model, false);
    ps_ui_set_model(&model);
    lv_obj_update_layout(box);
    PS_CHECK(lv_obj_get_child_count(box) == 1);
    PS_CHECK(find_entry(box, 27) == lv_obj_get_child(box, 0));
    PS_CHECK(find_entry(box, 26) == NULL);

    char *line = model.console[model.console_count - 1];
    memset(line, 'W', PS_UI_CONSOLE_WIDTH - 1);
    line[PS_UI_CONSOLE_WIDTH - 1] = '\0';
    model.console_seq++;
    ps_ui_set_model(&model);
    lv_obj_update_layout(box);
    lv_obj_t *wrapped = lv_obj_get_child(box, 0);
    PS_CHECK(strcmp(lv_label_get_text(wrapped), line) == 0);
    PS_CHECK(lv_obj_get_height(wrapped) > lv_obj_get_style_text_font(wrapped, 0)->line_height);
    lv_obj_clean(lv_layer_top());
}
