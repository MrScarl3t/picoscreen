#include "ps_ui_test_harness.h"

#include "ui/ps_ui_compare.h"

extern ps_ui_model s_model;

static void open_print_action_popup(ps_ui_model *model, const char *submitted) {
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    ps_modal_print(ps_ui_layer(), submitted);
    lv_obj_update_layout(ps_ui_layer());
}

static void check_io19_modal_targets(void) {
    static const char *const inputs[] = {"calibration/cube.gcode", "gcodes/calibration/cube.gcode"};
    ps_ui_model model;
    file_intent_capture cap;
    test_ui_fill_live(&model, false, true);
    model.control_enabled = true;
    model.active_screen = PS_SCREEN_ID_print;
    model.file_count = 1;
    snprintf(model.files[0].name, sizeof(model.files[0].name), "%s", "cube.gcode");
    snprintf(model.files[0].path, sizeof(model.files[0].path), "%s", "calibration/cube.gcode");
    snprintf(model.files[0].filament_type, sizeof(model.files[0].filament_type), "%s", "PLA");
    model.files[0].minutes = 30;
    model.files[0].grams = 20.0f;
    model.files[0].size = 100000;
    model.files[0].modified = 1700000000;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_file_intent, &cap);
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        lv_obj_t *layer;
        open_print_action_popup(&model, inputs[i]);
        layer = ps_ui_layer();
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, "cube.gcode", false) != NULL);
        memset(&cap, 0, sizeof(cap));
        test_ui_click_label_button(layer, "Print");
        lv_obj_update_layout(layer);
        PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) != NULL);
        test_ui_click_label_button(layer, "Confirm");
        lv_obj_update_layout(layer);
        PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
        PS_CHECK(strcmp(cap.text, "calibration/cube.gcode") == 0);
        lv_obj_clean(ps_ui_layer());

        open_print_action_popup(&model, inputs[i]);
        layer = ps_ui_layer();
        memset(&cap, 0, sizeof(cap));
        test_ui_click_label_button(layer, "+ Queue");
        lv_obj_update_layout(layer);
        PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_QUEUE_ADD);
        PS_CHECK(strcmp(cap.text, "calibration/cube.gcode") == 0);
        lv_obj_clean(ps_ui_layer());
    }
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    lv_obj_clean(lv_layer_top());
}

static void check_compare_bounds_clamped(void) {
    static ps_ui_model saved;
    ps_ui_model model;
    memcpy(&saved, &s_model, sizeof(saved));
    memset(&model, 0, sizeof(model));
    memset(&s_model, 0, sizeof(s_model));
    model.file_count = 255;
    model.queue_count = 255;
    model.history_count = 255;
    model.usb_file_count = 255;
    s_model.file_count = 255;
    s_model.queue_count = 255;
    s_model.history_count = 255;
    s_model.usb_file_count = 255;
    PS_CHECK(!ps_ui_files_differ(&model));
    model.files[PS_UI_FILES_MAX - 1].minutes = 1;
    PS_CHECK(ps_ui_files_differ(&model));
    model.files[PS_UI_FILES_MAX - 1].minutes = 0;
    model.queue[PS_UI_QUEUE_MAX - 1].minutes = 1;
    PS_CHECK(ps_ui_files_differ(&model));
    model.queue[PS_UI_QUEUE_MAX - 1].minutes = 0;
    model.history[PS_UI_HISTORY_MAX - 1].grams = 1.0f;
    PS_CHECK(ps_ui_files_differ(&model));
    model.history[PS_UI_HISTORY_MAX - 1].grams = 0.0f;
    model.usb_files[PS_UI_USB_FILES_MAX - 1].size = 1;
    PS_CHECK(ps_ui_files_differ(&model));
    model.usb_files[PS_UI_USB_FILES_MAX - 1].size = 0;
    model.usb_refreshing = true;
    PS_CHECK(ps_ui_files_differ(&model));
    model.usb_refreshing = false;
    model.current_meta_valid = true;
    PS_CHECK(ps_ui_files_differ(&model));
    model.current_meta_valid = false;
    model.current_estimated_s = 42;
    PS_CHECK(ps_ui_files_differ(&model));
    model.current_estimated_s = 0;
    model.current_filament_g = 1.5f;
    PS_CHECK(ps_ui_files_differ(&model));
    model.current_filament_g = 0.0f;
    snprintf(model.current_thumbnail, sizeof(model.current_thumbnail), "%s", "thumb-a");
    PS_CHECK(ps_ui_files_differ(&model));
    memcpy(&s_model, &saved, sizeof(saved));
}

void check_m21_file_action_popups(int32_t w, int32_t h) {
    static const char *const meta_expected =
        "30m \xE2\x80\xA2 20 g \xE2\x80\xA2 PLA \xE2\x80\xA2 97 KB";
    ps_ui_model model;
    ps_ui_model queue_off;
    ps_ui_model usb_model;
    ps_ui_model non_gcode;
    file_intent_capture cap;
    lv_obj_t *content;
    lv_obj_t *layer;

    memset(&cap, 0, sizeof(cap));
    test_ui_fill_live(&model, false, true);
    mock_flat_files(&model, 5);
    model.control_enabled = true;
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_print_folders_sync(&model);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_file_intent, &cap);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "print_1.gcode", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "print 1", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "GCODE", false) != NULL);
    PS_CHECK(test_ui_count_label_text(content, "Print", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Delete", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Del", false) == 0);

    lv_obj_t *first_card = tile_card_for_label(content, "print 1");
    PS_CHECK(first_card != NULL);
    if (first_card) {
        lv_obj_t *tiles = lv_obj_get_parent(first_card);
        PS_CHECK(count_buttons(first_card) == 0);
        PS_CHECK(tiles != NULL && count_buttons(tiles) == 0);
    }

    /* File popup metadata, gating and Print confirmation flow. */
    lv_obj_t *card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
    }
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, meta_expected, false) != NULL);
    lv_obj_t *print_label = test_ui_find_label_text(layer, "Print", false);
    lv_obj_t *queue_label = test_ui_find_label_text(layer, "+ Queue", false);
    lv_obj_t *cancel_label = test_ui_find_label_text(layer, "Cancel", false);
    PS_CHECK(print_label != NULL);
    PS_CHECK(queue_label != NULL);
    PS_CHECK(cancel_label && lv_color_eq(lv_obj_get_style_text_color(cancel_label, LV_PART_MAIN),
                                         ps_ui_m3_role_color(PS_UI_M3_ROLE_ON_SURFACE_VARIANT)));
    if (print_label) {
        lv_obj_t *button = lv_obj_get_parent(print_label);
        PS_CHECK(!lv_obj_has_state(button, LV_STATE_DISABLED));
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(ps_ui_m3_button_face(button), LV_PART_MAIN),
                             ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY)));
    }
    if (queue_label) {
        lv_obj_t *button = lv_obj_get_parent(queue_label);
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(ps_ui_m3_button_face(button), LV_PART_MAIN),
                             ps_ui_m3_role_color(PS_UI_M3_ROLE_SECONDARY_CONTAINER)));
    }
    lv_obj_t *delete_label = test_ui_find_label_text(layer, "Delete", false);
    PS_CHECK(delete_label != NULL);
    if (delete_label) {
        lv_obj_t *button = lv_obj_get_parent(delete_label);
        lv_obj_t *footer = lv_obj_get_parent(button);
        lv_obj_t *dialog = lv_obj_get_parent(footer);
        PS_CHECK(!lv_obj_has_state(button, LV_STATE_DISABLED));
        PS_CHECK(lv_obj_get_style_bg_opa(button, LV_PART_MAIN) == LV_OPA_TRANSP);
        PS_CHECK(lv_color_eq(lv_obj_get_style_text_color(delete_label, LV_PART_MAIN),
                             ps_ui_m3_role_color(PS_UI_M3_ROLE_ERROR)));
        PS_CHECK(footer == ps_ui_m3_modal_footer(dialog));
        PS_CHECK(lv_obj_get_style_pad_left(dialog, LV_PART_MAIN) ==
                 ps_ui_m3_scale_px(ps_ui_m3_tokens_compact() ? 16 : 24));
    }
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-file-popup", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    PS_CHECK(cap.calls == 0);
    test_ui_click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "print_1.gcode") == 0);
    PS_CHECK(cap.bed_mesh && cap.level && !cap.purge);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) == NULL);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* Queue action submits and closes. */
    card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card)
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "+ Queue", false) != NULL);
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "+ Queue");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_QUEUE_ADD);
    PS_CHECK(strcmp(cap.text, "print_1.gcode") == 0);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* Delete closes the action popup before opening the confirmation. */
    card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card)
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Delete");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Delete file?", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Delete print_1.gcode? This cannot be undone.",
                                     false) != NULL);
    PS_CHECK(cap.calls == 0);
    test_ui_click_label_button(layer, "Delete");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_FILE_DELETE && cap.confirmed);
    PS_CHECK(strcmp(cap.text, "gcodes/print_1.gcode") == 0);
    lv_obj_clean(ps_ui_layer());

    /* Queue-unavailable model hides + Queue in the popup. */
    queue_off = model;
    queue_off.caps.flags &= ~PS_CAP_JOB_QUEUE;
    queue_off.modules &= ~(1u << PS_MODULE_JOB_QUEUE);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &queue_off);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card)
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "+ Queue", false) == NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Print", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Delete", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Cancel", false) != NULL);
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* USB rows have no inline actions and open the tailored popup. */
    test_ui_fill_live(&usb_model, false, true);
    usb_model.control_enabled = true;
    usb_model.active_screen = PS_SCREEN_ID_print;
    mock_usb_files(&usb_model);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &usb_model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_USB);
    PS_CHECK(test_ui_find_label_text(content, "USB_Benchy.gcode", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "USB_Cube.gcode", false) != NULL);
    PS_CHECK(test_ui_count_label_text(content, "Print", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Delete", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Copy to Internal", false) == 0);
    lv_obj_t *usb_card = tile_card_for_label(content, "USB_Benchy.gcode");
    PS_CHECK(usb_card != NULL);
    if (usb_card) {
        PS_CHECK(count_buttons(usb_card) == 0);
        lv_obj_send_event(usb_card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
    }
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "USB_Benchy.gcode", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer,
                                     "22m \xE2\x80\xA2 42 g \xE2\x80\xA2 PLA \xE2\x80\xA2 468 KB",
                                     false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Print", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Copy to Internal", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Cancel", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Eject USB", false) == NULL);
    PS_CHECK(find_square_obj(layer, ps_modal_file_preview_size()) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-usb-popup", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) == NULL);
    test_ui_click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "usb/USB_Benchy.gcode") == 0);
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    usb_card = tile_card_for_label(content, "USB_Benchy.gcode");
    PS_CHECK(usb_card != NULL);
    if (usb_card)
        lv_obj_send_event(usb_card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Copy to Internal");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_FILE_COPY);
    PS_CHECK(strcmp(cap.text, "usb/USB_Benchy.gcode") == 0);
    PS_CHECK(strcmp(cap.dest, "gcodes/USB_Benchy.gcode") == 0);
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* Non-gcode USB file disables both Print and Copy. */
    non_gcode = usb_model;
    snprintf(non_gcode.usb_files[0].name, sizeof(non_gcode.usb_files[0].name), "%s", "notes.txt");
    snprintf(non_gcode.usb_files[0].path, sizeof(non_gcode.usb_files[0].path), "%s",
             "usb/notes.txt");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &non_gcode);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    usb_card = tile_card_for_label(content, "notes.txt");
    PS_CHECK(usb_card != NULL);
    if (usb_card)
        lv_obj_send_event(usb_card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    print_label = test_ui_find_label_text(layer, "Print", false);
    PS_CHECK(print_label && lv_obj_has_state(lv_obj_get_parent(print_label), LV_STATE_DISABLED));
    lv_obj_t *copy_label = test_ui_find_label_text(layer, "Copy to Internal", false);
    PS_CHECK(copy_label && lv_obj_has_state(lv_obj_get_parent(copy_label), LV_STATE_DISABLED));
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) == NULL);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    lv_obj_clean(lv_layer_top());

    check_io19_modal_targets();
    check_compare_bounds_clamped();
}
