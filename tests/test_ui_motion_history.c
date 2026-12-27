#include "ps_ui_test_harness.h"
#include "ui/screens/ps_console_terminal.h"
#include "ui/widgets/ps_ui_widgets.h"

static void check_unclipped(lv_obj_t *obj, lv_obj_t *through) {
    lv_area_t bounds;
    lv_obj_get_coords(obj, &bounds);
    for (lv_obj_t *p = lv_obj_get_parent(obj); p; p = lv_obj_get_parent(p)) {
        lv_area_t outer;
        lv_obj_get_coords(p, &outer);
        PS_CHECK(bounds.x1 >= outer.x1 && bounds.x2 <= outer.x2);
        PS_CHECK(bounds.y1 >= outer.y1 && bounds.y2 <= outer.y2);
        if (p == through)
            break;
    }
}

typedef struct {
    unsigned calls;
    ps_command_intent last;
} motion_capture;

static ps_err_t capture_motion(const ps_command_intent *intent, void *user_data) {
    motion_capture *capture = user_data;
    capture->calls++;
    capture->last = *intent;
    return PS_OK;
}

static void check_motion_actions(lv_obj_t *dialog) {
    motion_capture capture = {0};
    bool was_control = ps_ui_intent_control();
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(capture_motion, &capture);
    test_ui_click_label_button(dialog, "50 mm");
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    for (int axis = 0; axis < 3; axis++) {
        lv_obj_t *row = lv_obj_get_child(body, axis + 1);
        lv_obj_send_event(lv_obj_get_child(row, 1), LV_EVENT_CLICKED, NULL);
        PS_CHECK(capture.last.kind == PS_INTENT_JOG);
        PS_CHECK(capture.last.data.jog.axis == 'X' + axis);
        PS_CHECK(capture.last.data.jog.delta_mm == -50.0f);
        PS_CHECK(capture.last.data.jog.feedrate == (axis == 2 ? 600u : 3000u));
        lv_obj_send_event(lv_obj_get_child(row, 2), LV_EVENT_CLICKED, NULL);
        PS_CHECK(capture.last.data.jog.delta_mm == 50.0f);
        lv_obj_send_event(lv_obj_get_child(row, 3), LV_EVENT_CLICKED, NULL);
        PS_CHECK(capture.last.kind == PS_INTENT_HOME);
        PS_CHECK(capture.last.data.home.axes == (ps_home_axes)(PS_HOME_X + axis));
    }
    test_ui_click_label_button(dialog, "All");
    PS_CHECK(capture.calls == 10);
    PS_CHECK(capture.last.kind == PS_INTENT_HOME);
    PS_CHECK(capture.last.data.home.axes == PS_HOME_ALL);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(was_control);
}

static void check_tab_transition(ps_ui_model *model) {
    static const char *labels[] = {"First", "Second"};
    model->animations = true;
    model->motion_level = 0;
    ps_ui_set_model(model);
    lv_obj_t *bar = ps_ui_segment(lv_screen_active(), labels, 2, 0, NULL);
    lv_obj_t *first = ps_ui_segment_item(bar, 0);
    lv_obj_t *second = ps_ui_segment_item(bar, 1);
    lv_obj_t *indicator = lv_obj_get_child(lv_obj_get_parent(first), -1);
    ps_ui_segment_select(bar, 0, 1);
    lv_obj_update_layout(bar);
    PS_CHECK(!lv_obj_has_state(first, LV_STATE_CHECKED));
    PS_CHECK(lv_obj_has_state(second, LV_STATE_CHECKED));
    PS_CHECK(lv_obj_get_x(indicator) == lv_obj_get_x(second));
    model->motion_level = 2;
    ps_ui_set_model(model);
    ps_ui_segment_select(bar, 1, 0);
    lv_obj_update_layout(bar);
    bool animated = ps_ui_m3_context()->motion != M3_REDUCED;
    PS_CHECK(lv_obj_has_state(first, LV_STATE_CHECKED));
    PS_CHECK(lv_obj_get_x(indicator) == lv_obj_get_x(animated ? second : first));
    test_ui_advance_ms(400);
    lv_obj_update_layout(bar);
    PS_CHECK(lv_obj_get_x(indicator) == lv_obj_get_x(first));
    model->animations = false;
    ps_ui_set_model(model);
    ps_ui_segment_select(bar, 0, 1);
    lv_obj_update_layout(bar);
    PS_CHECK(lv_obj_get_x(indicator) == lv_obj_get_x(second));
    lv_obj_delete(bar);
}

static void check_scroll_toggle_spacing(void) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_t *row = ps_ui_row(screen);
    ps_console_terminal_tools(row);
    lv_obj_t *toggle = lv_obj_get_child(row, 1);
    lv_obj_t *marker = ps_ui_caption(row, "Terminal", PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_update_layout(row);
    int32_t x = lv_obj_get_x(marker);
    int32_t width = lv_obj_get_width(toggle);
    lv_obj_send_event(toggle, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(row);
    PS_CHECK(lv_obj_get_x(marker) == x);
    PS_CHECK(lv_obj_get_width(toggle) == width);
    lv_obj_send_event(toggle, LV_EVENT_CLICKED, NULL);
    lv_obj_delete(row);
}

static void check_nav_badge(ps_ui_model *model, int32_t scale) {
    ps_ui_m3_tokens_set_scale_pct(scale);
    ps_ui_rebuild();
    model->alert_count = 1;
    ps_shell_sync_model(model);
    lv_obj_t *shell = lv_obj_get_parent(ps_shell_content());
    lv_obj_t *side = lv_obj_get_child(shell, 0);
    lv_obj_t *nav = lv_obj_get_child(side, 0);
    lv_obj_t *pill = ps_ui_m3_nav_item_icon_anchor(nav, PS_SCREEN_ID_system);
    lv_obj_t *dot = pill ? lv_obj_get_child(pill, -1) : NULL;
    PS_CHECK(dot != NULL);
    if (dot) {
        lv_obj_update_layout(shell);
        PS_CHECK(lv_obj_get_width(dot) == ps_ui_m3_scale_px(8));
        check_unclipped(dot, pill);
    }
    model->alert_count = 0;
    ps_shell_sync_model(model);
}

void check_history_and_motion(int32_t w, int32_t h) {
    static const char *const statuses[] = {"cancelled", "completed", "failed", "error",
                                           "interrupted"};
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    model.history_count = sizeof(statuses) / sizeof(statuses[0]);
    for (uint8_t i = 0; i < model.history_count; ++i) {
        ps_ui_history_item *item = &model.history[i];
        snprintf(item->status, sizeof(item->status), "%s", statuses[i]);
        snprintf(item->name, sizeof(item->name), "long-print-name-0.12mm-%u.gcode", (unsigned)i);
    }
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    if ((w == 532 && h == 300) || (w == 800 && h == 480) || (w == 1024 && h == 600)) {
        int32_t scale = ps_ui_m3_tokens_scale_pct();
        check_nav_badge(&model, scale);
        if (w == 800)
            check_nav_badge(&model, 124);
        ps_ui_m3_tokens_set_scale_pct(scale);
        ps_ui_rebuild();
    }
    check_scroll_toggle_spacing();
    ps_print_show_tab(PS_PRINT_TAB_QUEUE);
    lv_refr_now(NULL);
    test_ui_dump_ppm("queue-history", w, h);
    lv_obj_t *position = test_ui_find_label_text(ps_shell_content(), "1", false);
    PS_CHECK(position != NULL);
    if (position)
        check_unclipped(position, NULL);
    for (uint8_t i = 0; i < model.history_count; ++i) {
        lv_obj_t *chip = test_ui_find_label_text(ps_shell_content(), statuses[i], false);
        PS_CHECK(chip != NULL);
        if (!chip)
            continue;
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(chip));
        check_unclipped(chip, card);
        PS_CHECK(lv_obj_get_height(card) <= lv_obj_get_height(lv_obj_get_parent(card)));
        lv_obj_scroll_to_view_recursive(card, LV_ANIM_OFF);
        lv_obj_update_layout(chip);
        check_unclipped(card, NULL);
    }
    ps_print_show_tab(PS_PRINT_TAB_FILES);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    ps_modal_motion(ps_ui_layer(), ps_ui_ctx_get());
    lv_refr_now(NULL);
    test_ui_dump_ppm("move-home", w, h);
    static const char *const controls[] = {"1 mm",       "10 mm",     "50 mm", "Home X",
                                           "Home Y",     "Home Z",    "All",   "Extrude 10",
                                           "Retract 10", "Motors off"};
    for (size_t i = 0; i < sizeof(controls) / sizeof(controls[0]); ++i) {
        lv_obj_t *label = test_ui_find_label_text(ps_ui_layer(), controls[i], false);
        PS_CHECK(label != NULL);
        if (label) {
            check_unclipped(lv_obj_get_parent(label), NULL);
            check_unclipped(label, NULL);
        }
    }
    lv_obj_t *title = test_ui_find_label_text(ps_ui_layer(), "Move / Home", false);
    PS_CHECK(title != NULL);
    if (title) {
        lv_obj_t *dialog = lv_obj_get_parent(lv_obj_get_parent(title));
        lv_obj_t *body = ps_ui_m3_modal_body(dialog);
        PS_CHECK(!lv_obj_is_scrollable(dialog));
        if ((w == 532 && h == 300) || (w == 800 && h == 480) || (w == 1024 && h == 600))
            PS_CHECK(!lv_obj_is_scrollable(body));
        check_motion_actions(dialog);
    }
    lv_obj_clean(ps_ui_layer());
    if (w == 532 && h == 300 && !getenv("PS_UI_CAPTURE_THEME"))
        check_tab_transition(&model);
}

void check_shared_styles_reinit(void) {
    for (unsigned cycle = 0; cycle < 2; cycle++) {
        lv_init();
        lv_display_t *display = lv_display_create(64, 64);
        PS_CHECK(display != NULL);
        if (display) {
            lv_obj_t *box = lv_obj_create(lv_display_get_screen_active(display));
            lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
            lv_obj_set_style_pad_all(box, 12, 0);
            ps_ui_transparent(box);
            PS_CHECK(lv_obj_get_style_bg_opa(box, LV_PART_MAIN) == LV_OPA_TRANSP);
            PS_CHECK(lv_obj_get_style_pad_left(box, LV_PART_MAIN) == 0);

            lv_obj_t *label = lv_label_create(box);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
            ps_ui_single_line(label);
            PS_CHECK(lv_obj_get_style_text_align(label, LV_PART_MAIN) == LV_TEXT_ALIGN_LEFT);
            ps_ui_fit(label);
            PS_CHECK(lv_label_get_long_mode(label) == LV_LABEL_LONG_DOT);
            lv_display_delete(display);
        }
        lv_deinit();
    }
}
