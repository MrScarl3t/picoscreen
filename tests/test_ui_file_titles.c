#include "ps_ui_test_harness.h"

void check_print_titles_and_badges(int32_t w, int32_t h) {
    static const char *const raws[] = {"base+miffy+box_PLA_0.16mm_2h35m.gcode", "model.3mf",
                                       "notes.txt", "blob.bin"};
    static const char *const titles[] = {"base miffy box", "model", "notes", "blob"};
    static const char *const text_exts[] = {".txt", ".cfg",  ".log",  ".md",
                                            ".ini", ".json", ".yaml", ".yml"};
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *layer;
    lv_obj_t *card;
    lv_obj_t *badge;
    char out[96];
    char ext_name[32];
    file_intent_capture cap;
    ps_ui_m3_role_t bg = PS_UI_M3_ROLE_COUNT;
    ps_ui_m3_role_t fg = PS_UI_M3_ROLE_COUNT;

    ps_print_smart_title("base+miffy+box_PLA_0.16mm_2h35m.gcode", out, sizeof(out));
    PS_CHECK(strcmp(out, "base miffy box") == 0);
    ps_print_smart_title("Benchy_PETG_0.2MM_18m41s.GCODE", out, sizeof(out));
    PS_CHECK(strcmp(out, "Benchy") == 0);
    ps_print_smart_title("file.name_v2+final.gco", out, sizeof(out));
    PS_CHECK(strcmp(out, "file.name v2 final") == 0);
    ps_print_smart_title("My_Model.3mf", out, sizeof(out));
    PS_CHECK(strcmp(out, "My Model") == 0);
    ps_print_smart_title("PLA_0.2mm_35m.gcode", out, sizeof(out));
    PS_CHECK(strcmp(out, "PLA_0.2mm_35m.gcode") == 0);
    ps_print_smart_title("", out, sizeof(out));
    PS_CHECK(out[0] == '\0');
    ps_print_smart_title(NULL, out, sizeof(out));
    PS_CHECK(out[0] == '\0');

    PS_CHECK(ps_print_file_type_of("x.gcode") == PS_PRINT_FILE_GCODE);
    PS_CHECK(ps_print_file_type_of("x.GCO") == PS_PRINT_FILE_GCODE);
    PS_CHECK(ps_print_file_type_of("x.g") == PS_PRINT_FILE_GCODE);
    PS_CHECK(ps_print_file_type_of("x.3mf") == PS_PRINT_FILE_3MF);
    PS_CHECK(ps_print_file_type_of("x.3MF") == PS_PRINT_FILE_3MF);
    for (size_t i = 0; i < sizeof(text_exts) / sizeof(text_exts[0]); i++) {
        snprintf(ext_name, sizeof(ext_name), "note%s", text_exts[i]);
        PS_CHECK(ps_print_file_type_of(ext_name) == PS_PRINT_FILE_TEXT);
    }
    PS_CHECK(ps_print_file_type_of("blob.bin") == PS_PRINT_FILE_UNKNOWN);
    PS_CHECK(ps_print_file_type_of("noext") == PS_PRINT_FILE_UNKNOWN);
    PS_CHECK(ps_print_file_type_of(NULL) == PS_PRINT_FILE_UNKNOWN);
    PS_CHECK(strcmp(ps_print_file_type_label(PS_PRINT_FILE_GCODE), "GCODE") == 0);
    PS_CHECK(strcmp(ps_print_file_type_label(PS_PRINT_FILE_3MF), "3MF") == 0);
    PS_CHECK(strcmp(ps_print_file_type_label(PS_PRINT_FILE_TEXT), "TXT") == 0);
    PS_CHECK(strcmp(ps_print_file_type_label(PS_PRINT_FILE_UNKNOWN), "N/A") == 0);

    ps_print_badge_roles(PS_PRINT_FILE_GCODE, &bg, &fg);
    PS_CHECK(bg == PS_UI_M3_ROLE_PRIMARY_CONTAINER && fg == PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
    ps_print_badge_roles(PS_PRINT_FILE_3MF, &bg, &fg);
    PS_CHECK(bg == PS_UI_M3_ROLE_SECONDARY_CONTAINER && fg == PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
    ps_print_badge_roles(PS_PRINT_FILE_TEXT, &bg, &fg);
    PS_CHECK(bg == PS_UI_M3_ROLE_SURFACE_HIGH && fg == PS_UI_M3_ROLE_ON_SURFACE);
    ps_print_badge_roles(PS_PRINT_FILE_UNKNOWN, &bg, &fg);
    PS_CHECK(bg == PS_UI_M3_ROLE_ERROR_CONTAINER && fg == PS_UI_M3_ROLE_ON_ERROR_CONTAINER);

    test_ui_fill_live(&model, false, true);
    model.control_enabled = true;
    model.link_state = PS_LINK_LIVE;
    model.active_screen = PS_SCREEN_ID_print;
    model.file_layout = PS_PRINT_LAYOUT_AUTO;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    model.file_count = 4;
    for (uint8_t i = 0; i < model.file_count; i++) {
        memset(&model.files[i], 0, sizeof(model.files[i]));
        snprintf(model.files[i].name, sizeof(model.files[i].name), "%s", raws[i]);
        snprintf(model.files[i].path, sizeof(model.files[i].path), "%s", raws[i]);
        snprintf(model.files[i].filament_type, sizeof(model.files[i].filament_type), "PLA");
        model.files[i].minutes = 30u;
        model.files[i].grams = 20.0f;
        model.files[i].size = 100000u;
    }
    ps_print_folders_sync(&model);
    ps_ui_intent_set_control(true);
    memset(&cap, 0, sizeof(cap));
    ps_ui_intent_set_sink(sink_capture_file_intent, &cap);
    content = build_print_files_view(&model, w, h, "print-smart-badges");
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    for (size_t i = 0; i < sizeof(titles) / sizeof(titles[0]); i++) {
        PS_CHECK(test_ui_find_label_text(content, titles[i], false) != NULL);
    }
    PS_CHECK(test_ui_find_label_text(content, "base+miffy+box_PLA_0.16mm_2h35m.gcode", false) ==
             NULL);
    PS_CHECK(test_ui_count_label_text(content, "GCODE", false) >= 1);
    PS_CHECK(test_ui_find_label_text(content, "3MF", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "TXT", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "N/A", false) != NULL);

    badge = test_ui_find_label_text(content, "GCODE", false);
    PS_CHECK(badge != NULL);
    if (badge) {
        PS_CHECK(!lv_obj_is_clickable(badge));
        PS_CHECK(lv_obj_is_event_bubble(badge));
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY_CONTAINER)));
    }
    badge = test_ui_find_label_text(content, "3MF", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             ps_ui_m3_role_color(PS_UI_M3_ROLE_SECONDARY_CONTAINER)));
    badge = test_ui_find_label_text(content, "TXT", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             ps_ui_m3_role_color(PS_UI_M3_ROLE_SURFACE_HIGH)));
    badge = test_ui_find_label_text(content, "N/A", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             ps_ui_m3_role_color(PS_UI_M3_ROLE_ERROR_CONTAINER)));

    card = tile_card_for_label(content, "base miffy box");
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
        layer = ps_ui_layer();
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, "base+miffy+box_PLA_0.16mm_2h35m.gcode", false) !=
                 NULL);
        test_ui_click_label_button(layer, "Cancel");
        lv_obj_update_layout(layer);
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    }

    card = tile_card_for_label(content, "blob");
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
        layer = ps_ui_layer();
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, "blob.bin", false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, "Unsupported file type", false) != NULL);
        lv_obj_t *print_label = test_ui_find_label_text(layer, "Print", false);
        PS_CHECK(print_label != NULL &&
                 lv_obj_has_state(lv_obj_get_parent(print_label), LV_STATE_DISABLED));
        lv_obj_t *queue_label = test_ui_find_label_text(layer, "+ Queue", false);
        PS_CHECK(queue_label != NULL &&
                 lv_obj_has_state(lv_obj_get_parent(queue_label), LV_STATE_DISABLED));
        lv_obj_t *delete_label = test_ui_find_label_text(layer, "Delete", false);
        PS_CHECK(delete_label != NULL &&
                 !lv_obj_has_state(lv_obj_get_parent(delete_label), LV_STATE_DISABLED));
        lv_obj_t *mesh_label = test_ui_find_label_text(layer, "Bed Mesh", false);
        PS_CHECK(mesh_label != NULL);
        if (mesh_label) {
            /* The segmented template places its label in a row inside the visual face. */
            lv_obj_t *row = lv_obj_get_parent(mesh_label);
            lv_obj_t *face = lv_obj_get_parent(row);
            lv_obj_t *segment = lv_obj_get_parent(face);
            PS_CHECK(lv_obj_has_state(segment, LV_STATE_DISABLED));
        }
        if (print_label)
            lv_obj_send_event(lv_obj_get_parent(print_label), LV_EVENT_CLICKED, NULL);
        if (queue_label)
            lv_obj_send_event(lv_obj_get_parent(queue_label), LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(layer);
        PS_CHECK(cap.calls == 0);
        test_ui_click_label_button(layer, "Cancel");
        lv_obj_update_layout(layer);
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    }
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    lv_obj_clean(lv_layer_top());
}
