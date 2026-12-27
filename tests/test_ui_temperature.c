#include "ps_ui_test_harness.h"

#include "ui/widgets/ps_ui_widgets.h"
static ps_err_t sink_result(const ps_command_intent *intent, void *user_data) {
    (void)intent;
    return *(const ps_err_t *)user_data;
}

static void toast_delete_cb(lv_event_t *e) {
    bool *deleted = lv_event_get_user_data(e);
    if (deleted)
        *deleted = true;
}

static const char *toast_text(lv_obj_t *toast) {
    lv_obj_t *row = toast ? lv_obj_get_child(toast, 0) : NULL;
    lv_obj_t *label = row ? lv_obj_get_child(row, 0) : NULL;
    return label && lv_obj_check_type(label, &lv_label_class) ? lv_label_get_text(label) : "";
}
void check_command_feedback_toast(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    lv_obj_t *banner = lv_obj_get_child(ps_shell_content(), 1);
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(banner != NULL);
    PS_CHECK(layer == lv_layer_top());
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    ps_err_t result = PS_OK;
    ps_ui_intent_set_sink(sink_result, &result);

    PS_CHECK(ps_ui_intent_submit(ps_intent_home(PS_HOME_ALL)) == PS_OK);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *first = lv_obj_get_child(layer, 0);
    PS_CHECK(first != NULL);
    PS_CHECK(strcmp(toast_text(first), "Command sent to Moonraker") == 0);
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    bool first_deleted = false;
    lv_obj_add_event_cb(first, toast_delete_cb, LV_EVENT_DELETE, &first_deleted);
    result = PS_ERR_IO;
    PS_CHECK(ps_ui_intent_submit(ps_intent_home(PS_HOME_ALL)) == PS_ERR_IO);
    PS_CHECK(first_deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *second = lv_obj_get_child(layer, 0);
    PS_CHECK(second != NULL);
    PS_CHECK(strcmp(toast_text(second), "Not connected to Moonraker") == 0);
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    lv_obj_clean(layer);
    ps_toast(layer, "First notice");
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *first_plain = lv_obj_get_child(layer, 0);
    PS_CHECK(first_plain != NULL);
    PS_CHECK(strcmp(toast_text(first_plain), "First notice") == 0);
    bool plain_deleted = false;
    lv_obj_add_event_cb(first_plain, toast_delete_cb, LV_EVENT_DELETE, &plain_deleted);
    ps_toast(layer, "Second notice");
    PS_CHECK(plain_deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(strcmp(toast_text(lv_obj_get_child(layer, 0)), "Second notice") == 0);

    lv_obj_clean(layer);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

void check_temp_apply_toast(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    model.animations = true;
    model.motion_level = 2;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    ps_err_t result = PS_OK;
    ps_ui_intent_set_sink(sink_result, &result);

    ps_modal_temp(layer, ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 205);
    PS_CHECK(ps_temp_open_dialog != NULL);
    temp_state *st = lv_obj_get_user_data(ps_temp_open_dialog);
    PS_CHECK(st != NULL && st->apply != NULL);
    PS_CHECK(lv_obj_has_state(st->apply, LV_STATE_DISABLED));
    lv_obj_send_event(st->apply, LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_temp_open_dialog != NULL);
    lv_obj_t *plus = test_ui_find_label_text(ps_temp_open_dialog, "+", false);
    PS_CHECK(plus != NULL);
    if (plus) {
        lv_obj_send_event(lv_obj_get_parent(plus), LV_EVENT_PRESSED, NULL);
        lv_obj_send_event(lv_obj_get_parent(plus), LV_EVENT_RELEASED, NULL);
    }
    PS_CHECK(!lv_obj_has_state(st->apply, LV_STATE_DISABLED));
    lv_obj_send_event(st->apply, LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_temp_open_dialog == NULL);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *toast = lv_obj_get_child(layer, 0);
    PS_CHECK(toast != NULL);
    PS_CHECK(strcmp(toast_text(toast), "Command sent to Moonraker") == 0);

    bool deleted = false;
    lv_obj_add_event_cb(toast, toast_delete_cb, LV_EVENT_DELETE, &deleted);
    int32_t initial_y = lv_obj_get_style_translate_y(toast, 0);
    bool slides = ps_ui_m3_context()->motion != M3_REDUCED;
    PS_CHECK(slides ? initial_y > 0 : initial_y == 0);
    test_ui_advance_ms(70);
    if (slides)
        PS_CHECK(lv_obj_get_style_translate_y(toast, 0) < initial_y);
    PS_CHECK(lv_obj_get_style_opa(toast, 0) == LV_OPA_COVER);
    test_ui_advance_ms(70);
    PS_CHECK(!deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    test_ui_advance_ms(slides ? 3400 : 2800);
    PS_CHECK(deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

void check_temp_stepper(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    gcode_capture commands = {0};
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &commands);

    const int steps[] = {1, 5, 10};
    const char *signs[] = {"-", "+"};
    const int max = (int)PS_INTENT_MAX_TOOLHEAD_C;
    const int initial[] = {100, 1, max - 1};
    for (size_t i = 0; i < sizeof(initial) / sizeof(initial[0]); i++) {
        ps_modal_temp(layer, ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, initial[i]);
        lv_obj_t *dialog = ps_temp_open_dialog;
        PS_CHECK(dialog != NULL);
        if (!dialog)
            break;
        temp_state *st = lv_obj_get_user_data(dialog);
        lv_obj_t *minus = test_ui_find_label_text(dialog, signs[0], false);
        lv_obj_t *plus = test_ui_find_label_text(dialog, signs[1], false);
        lv_obj_t *cancel = test_ui_find_label_text(dialog, "Cancel", false);
        PS_CHECK(st && minus && plus && cancel);
        if (!st || !minus || !plus || !cancel)
            break;
        lv_obj_t *buttons[] = {lv_obj_get_parent(minus), lv_obj_get_parent(plus)};

        if (i == 0) {
            PS_CHECK(strcmp(lv_label_get_text(st->readout), "100 °C") == 0);
            for (int tool = 1; tool < 4; tool++) {
                char name[8];
                snprintf(name, sizeof(name), "T%d", tool);
                lv_obj_t *label = test_ui_find_label_text(dialog, name, false);
                PS_CHECK(label && lv_obj_has_state(lv_obj_get_parent(label), LV_STATE_DISABLED));
            }
            model.snap.hotend.present = true;
            model.snap.hotend.current_c = 42;
            ps_ui_set_model(&model);
            test_ui_advance_ms(500);
            PS_CHECK(strcmp(lv_label_get_text(st->state_label), "Now 42 °C") == 0);
            model.snap.hotend.present = false;
            ps_ui_set_model(&model);
            test_ui_advance_ms(500);
            PS_CHECK(strcmp(lv_label_get_text(st->state_label), "Now -") == 0);
            model.snap.hotend.present = true;
            ps_ui_set_model(&model);
            if (st->pills[1]) {
                lv_obj_send_event(st->pills[1], LV_EVENT_CLICKED, NULL);
                PS_CHECK(st->active == 1);
                lv_obj_send_event(st->pills[0], LV_EVENT_CLICKED, NULL);
                PS_CHECK(st->active == 0);
                PS_CHECK(strcmp(lv_label_get_text(st->readout), "100 °C") == 0);
            }
            int target = initial[i];
            for (size_t j = 0; j < sizeof(steps) / sizeof(steps[0]); j++) {
                lv_obj_send_event(st->step_pills[j], LV_EVENT_CLICKED, NULL);
                for (int k = 0; k < 2; k++) {
                    int delta = k == 0 ? -steps[j] : steps[j];
                    lv_obj_send_event(buttons[k], LV_EVENT_PRESSED, NULL);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    lv_obj_send_event(buttons[k], LV_EVENT_RELEASED, NULL);
                    test_ui_advance_ms(90);
                    PS_CHECK(st->target[st->active] == target);

                    lv_obj_send_event(buttons[k], LV_EVENT_PRESSED, NULL);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    test_ui_advance_ms(90);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    test_ui_advance_ms(90);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    lv_obj_send_event(buttons[k], LV_EVENT_PRESS_LOST, NULL);
                    test_ui_advance_ms(90);
                    PS_CHECK(st->target[st->active] == target);
                }
            }
        } else {
            int bound = i == 1 ? 0 : max;
            lv_obj_send_event(buttons[i - 1], LV_EVENT_PRESSED, NULL);
            PS_CHECK(st->target[st->active] == bound);
            test_ui_advance_ms(90);
            PS_CHECK(st->target[st->active] == bound);
        }

        lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
        PS_CHECK(ps_temp_open_dialog == NULL);
        test_ui_advance_ms(500);
        PS_CHECK(commands.calls == 0);
    }

    lv_obj_clean(layer);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

typedef struct {
    int calls;
    ps_command_intent intent;
} preheat_capture;

static ps_err_t sink_capture_preheat(const ps_command_intent *intent, void *user_data) {
    preheat_capture *capture = user_data;
    capture->calls++;
    capture->intent = *intent;
    return PS_OK;
}

static lv_obj_t *preheat_button(lv_obj_t *modal, const char *text) {
    lv_obj_t *label = test_ui_find_label_text(modal, text, false);
    PS_CHECK(label != NULL);
    return label ? lv_obj_get_parent(label) : NULL;
}

static void check_preheat_choice(lv_obj_t *layer, uint8_t tool, const char *summary,
                                 const char *material, uint8_t preset, bool bed) {
    preheat_capture captured = {0};
    ps_ui_intent_set_sink(sink_capture_preheat, &captured);
    ps_modal_preheat(layer, ps_ui_ctx_get());
    lv_obj_t *modal = lv_obj_get_child(layer, 0);
    PS_CHECK(modal != NULL);
    if (!modal) {
        ps_ui_intent_set_sink(NULL, NULL);
        return;
    }

    lv_obj_t *sliders[1];
    int slider_count = 0;
    collect_sliders(modal, sliders, &slider_count, 1);
    PS_CHECK(slider_count == 0);
    PS_CHECK(test_ui_find_textarea(modal) == NULL);

    char name[12];
    snprintf(name, sizeof(name), "T%u", (unsigned)tool);
    lv_obj_t *chip = preheat_button(modal, name);
    if (chip) {
        PS_CHECK(!lv_obj_has_state(chip, LV_STATE_DISABLED));
        lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
        PS_CHECK(ps_ui_m3_button_get_checked(chip));
    }

    lv_obj_t *pla = preheat_button(modal, "PLA");
    if (pla)
        PS_CHECK(effectively_visible(pla) == (material != NULL));
    if (material)
        test_ui_click_label_button(modal, material);
    PS_CHECK(test_ui_find_label_text(modal, summary, false) != NULL);

    test_ui_click_label_button(modal, "Apply");
    PS_CHECK(captured.calls == 1);
    PS_CHECK(captured.intent.kind == PS_INTENT_PREHEAT);
    PS_CHECK(captured.intent.data.preheat.preset == preset);
    PS_CHECK(captured.intent.data.preheat.tool == tool);
    PS_CHECK(captured.intent.data.preheat.heat_bed == bed);

    ps_ui_intent_set_sink(NULL, NULL);
    lv_obj_clean(layer);
}

static void check_preheat_tool_colors(lv_obj_t *modal) {
    const char *const tools[] = {"T0", "T1", "T2", "T3"};
    lv_color_t colors[PS_PREHEAT_TOOL_COUNT];
    for (uint8_t i = 0; i < PS_PREHEAT_TOOL_COUNT; i++) {
        lv_obj_t *chip = preheat_button(modal, tools[i]);
        lv_obj_t *dot = chip ? lv_obj_get_child(chip, 1) : NULL;
        PS_CHECK(dot != NULL);
        if (!dot)
            return;
        colors[i] = lv_obj_get_style_bg_color(dot, 0);
        for (uint8_t j = 0; j < i; j++)
            PS_CHECK(!lv_color_eq(colors[i], colors[j]));
    }
    PS_CHECK(lv_color_eq(colors[0], ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY)));
}

void check_adaptive_preheat(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    const char heaters[][PS_OBJECT_NAME_MAX] = {"extruder", "extruder1", "extruder2", "extruder3"};
    memcpy(model.caps.objects, heaters, sizeof(heaters));
    model.caps.object_count = sizeof(heaters) / sizeof(heaters[0]);
    model.caps.flags |= PS_CAP_EXTRUDER | PS_CAP_HEATER_BED;
#if PS_TIER_ID >= 3
    model.spools.lane_count = 3;
    model.spools.lanes[0] = (ps_tool_lane){.index = 2, .spool_id = 7, .present = true};
    model.spools.lanes[1] = (ps_tool_lane){.index = 3, .material = "unknown", .present = true};
    model.spools.lanes[2] = (ps_tool_lane){.index = 1, .material = "petg", .present = true};
    model.spools.spool_count = 1;
    model.spools.spools[0] = (ps_spool){.id = 7, .material = "ABS"};
    model.spools.active_id = 7;
#endif

    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);

    check_preheat_choice(layer, 0, "PLA 205 °C\nBed 60 °C", "PLA", 0, true);
#if PS_TIER_ID >= 3
    check_preheat_choice(layer, 1, "Loaded: PETG 240 °C", NULL, 1, false);
    check_preheat_choice(layer, 2, "Loaded: ABS 260 °C", NULL, 2, false);
#else
    check_preheat_choice(layer, 1, "PETG 240 °C", "PETG", 1, false);
    check_preheat_choice(layer, 2, "ABS 260 °C", "ABS", 2, false);
#endif
    check_preheat_choice(layer, 3, "TPU 230 °C", "TPU", 3, false);

    model.caps.object_count = 1;
    model.caps.flags &= ~PS_CAP_HEATER_BED;
#if PS_TIER_ID >= 3
    model.spools.lane_count = 0;
#endif
    ps_ui_build(lv_screen_active(), &model);
    lv_obj_clean(layer);
    ps_modal_preheat(layer, ps_ui_ctx_get());
    lv_obj_t *modal = lv_obj_get_child(layer, 0);
    check_preheat_tool_colors(modal);
    lv_obj_t *t0 = preheat_button(modal, "T0");
    lv_obj_t *t1 = preheat_button(modal, "T1");
    if (t0 && t1) {
        PS_CHECK(lv_obj_has_state(t1, LV_STATE_DISABLED));
        lv_obj_send_event(t1, LV_EVENT_CLICKED, NULL);
        PS_CHECK(ps_ui_m3_button_get_checked(t0));
        PS_CHECK(!ps_ui_m3_button_get_checked(t1));
    }
    lv_obj_clean(layer);
#if PS_TIER_ID >= 3
    check_preheat_choice(layer, 0, "Loaded: ABS 260 °C", NULL, 2, false);
#else
    check_preheat_choice(layer, 0, "PLA 205 °C", "PLA", 0, false);
#endif
    ps_ui_intent_set_control(false);
}
