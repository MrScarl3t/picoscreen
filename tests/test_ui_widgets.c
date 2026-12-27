#include "ps_ui_test_harness.h"

#include <math.h>

#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_temp_dialog.h"
#include "ui/widgets/ps_viz_mesh.h"
#include "ui/widgets/ps_viz_spool.h"

static unsigned widget_timer_count(void) {
    unsigned count = 0;
    for (lv_timer_t *timer = lv_timer_get_next(NULL); timer; timer = lv_timer_get_next(timer))
        count++;
    return count;
}

static void widget_advance_ms(uint32_t ms) {
    lv_tick_inc(ms);
    lv_timer_handler();
}

static lv_obj_t *widget_find_label(lv_obj_t *obj, const char *text) {
    if (!obj || !text)
        return NULL;
    if (lv_obj_check_type(obj, &lv_label_class) && strcmp(lv_label_get_text(obj), text) == 0)
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *match = widget_find_label(lv_obj_get_child(obj, (int32_t)i), text);
        if (match)
            return match;
    }
    return NULL;
}

static lv_obj_t *widget_control(lv_obj_t *root, const char *text) {
    lv_obj_t *label = widget_find_label(root, text);
    return label ? lv_obj_get_parent(label) : NULL;
}

static void widget_check_target_obj(lv_obj_t *control) {
    PS_CHECK(control != NULL);
    if (!control)
        return;
    lv_area_t area;
    lv_obj_get_click_area(control, &area);
    int32_t width = area.x2 - area.x1 + 1;
    int32_t height = area.y2 - area.y1 + 1;
    PS_CHECK(width >= 48);
    PS_CHECK(height >= 48);
}

static void widget_check_target(lv_obj_t *root, const char *text) {
    widget_check_target_obj(widget_control(root, text));
}

static lv_obj_t *widget_find_stepper(lv_obj_t *obj, int delta) {
    if (!obj)
        return NULL;
    lv_obj_t *first = lv_obj_get_child(obj, 0);
    if (lv_obj_is_clickable(obj) && lv_obj_get_user_data(obj) == (void *)(intptr_t)delta &&
        (!first || !lv_obj_check_type(first, &lv_label_class)))
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *match = widget_find_stepper(lv_obj_get_child(obj, (int32_t)i), delta);
        if (match)
            return match;
    }
    return NULL;
}

static uint32_t spool_checksum(const lv_image_dsc_t *dsc) {
    const uint32_t *pixels = (const uint32_t *)dsc->data;
    uint32_t checksum = 0;
    for (size_t i = 0; i < dsc->data_size / sizeof(*pixels); i++)
        checksum = checksum * 33U + pixels[i];
    return checksum;
}

static void check_spool_widget(void) {
    lv_obj_t *parent = lv_obj_create(lv_screen_active());
    PS_CHECK(parent != NULL);
    if (!parent)
        return;
    lv_obj_set_size(parent, 200, 200);
    unsigned timers_before = widget_timer_count();
    lv_obj_t *spool = ps_viz_spool_create(parent, 72);
    PS_CHECK(spool != NULL);
    if (!spool) {
        lv_obj_delete(parent);
        return;
    }
    lv_obj_update_layout(parent);
    PS_CHECK(lv_obj_get_width(spool) == 72);
    ps_viz_spool_set_color(spool, 0xDE7639u);
    lv_refr_now(lv_display_get_default());
    lv_obj_t *image = lv_obj_get_child(spool, 0);
    lv_obj_t *label = lv_obj_get_child(spool, 1);
    PS_CHECK(image != NULL && label != NULL);
    if (!image || !label) {
        lv_obj_delete(parent);
        return;
    }
    const lv_image_dsc_t *dsc = lv_image_get_src(image);
    PS_CHECK(dsc != NULL);
    if (!dsc) {
        lv_obj_delete(parent);
        return;
    }
    PS_CHECK(dsc->header.cf == LV_COLOR_FORMAT_ARGB8888);
    PS_CHECK(dsc->header.w == 72 && dsc->header.h == 72);
    const uint32_t *pixels = (const uint32_t *)dsc->data;
    PS_CHECK(pixels[0] == 0u);
    /* UI-31: label uses bridge-resolved Roboto and not raw Montserrat. */
    PS_CHECK(lv_obj_get_style_text_font(label, LV_PART_MAIN) == ps_ui_m3_font_px(12, 400));
    PS_CHECK(strcmp(lv_label_get_text(label), "0%") == 0);

    uint32_t checksum = 0;
    static const int32_t samples[] = {0, 18, 48, 74, 92, 100};
    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        ps_viz_spool_set_value(spool, samples[i]);
        uint32_t next = spool_checksum(dsc);
        PS_CHECK(next != checksum);
        checksum = next;
        char expect[8];
        snprintf(expect, sizeof(expect), "%d%%", (int)samples[i]);
        PS_CHECK(strcmp(lv_label_get_text(label), expect) == 0);
    }
    ps_viz_spool_set_value(spool, -5);
    PS_CHECK(strcmp(lv_label_get_text(label), "0%") == 0);
    ps_viz_spool_set_value(spool, 250);
    PS_CHECK(strcmp(lv_label_get_text(label), "100%") == 0);

    /* Retheme generation re-renders the existing raster in place. */
    ps_ui_m3_mode_t old_mode = ps_ui_m3_tokens_mode();
    uint32_t dark_sum = spool_checksum(dsc);
    ps_ui_m3_tokens_set_mode(old_mode == PS_UI_M3_MODE_DARK ? PS_UI_M3_MODE_LIGHT
                                                            : PS_UI_M3_MODE_DARK);
    ps_ui_m3_update();
    lv_obj_invalidate(spool);
    lv_refr_now(lv_display_get_default());
    PS_CHECK(spool_checksum(dsc) != dark_sum);
    ps_ui_m3_tokens_set_mode(old_mode);
    ps_ui_m3_update();
    lv_obj_invalidate(spool);
    lv_refr_now(lv_display_get_default());

    bool animations = ps_ui_m3_decorations_enabled();
    ps_viz_spool_set_active(spool, true);
    lv_refr_now(lv_display_get_default());
    if (animations)
        PS_CHECK(widget_timer_count() == timers_before + 1);
    else
        PS_CHECK(widget_timer_count() == timers_before);
    ps_viz_spool_set_paused(spool, true);
    PS_CHECK(widget_timer_count() == timers_before);
    ps_viz_spool_set_active(spool, false);
    lv_obj_delete(spool);
    PS_CHECK(widget_timer_count() == timers_before);

    /* Small spool uses the 10 px resolved font and clamps bounds. */
    lv_obj_t *small = ps_viz_spool_create(parent, 8);
    PS_CHECK(small != NULL);
    if (small) {
        lv_obj_update_layout(parent);
        PS_CHECK(lv_obj_get_width(small) == 24);
        lv_obj_t *small_label = lv_obj_get_child(small, 1);
        PS_CHECK(small_label != NULL);
        if (small_label)
            PS_CHECK(lv_obj_get_style_text_font(small_label, LV_PART_MAIN) ==
                     ps_ui_m3_font_px(10, 400));
        lv_obj_delete(small);
    }
    lv_obj_t *large = ps_viz_spool_create(parent, 300);
    PS_CHECK(large != NULL);
    if (large) {
        lv_obj_update_layout(parent);
        PS_CHECK(lv_obj_get_width(large) == 128);
        lv_obj_delete(large);
    }
    lv_obj_delete(parent);
}

static unsigned s_mesh_triangles;
static void mesh_triangle_cb(lv_event_t *event) {
    lv_draw_triangle_dsc_t *triangle = lv_draw_task_get_triangle_dsc(lv_event_get_param(event));
    if (!triangle)
        return;
    s_mesh_triangles++;
}

static void check_mesh_widget(void) {
    lv_obj_t *parent = lv_obj_create(lv_screen_active());
    PS_CHECK(parent != NULL);
    if (!parent)
        return;
    lv_obj_set_size(parent, 200, 200);
    lv_obj_t *mesh = ps_viz_mesh_create(parent, 2, 2);
    PS_CHECK(mesh != NULL);
    if (!mesh) {
        lv_obj_delete(parent);
        return;
    }
    lv_obj_set_size(mesh, 150, 150);
    float lo = -1.0f, hi = -1.0f;
    PS_CHECK(!ps_viz_mesh_get_range(mesh, &lo, &hi));
    ps_viz_mesh_set_point(mesh, 0, 0, 1.0f);
    ps_viz_mesh_set_point(mesh, 1, 0, 5.0f);
    ps_viz_mesh_set_point(mesh, 0, 1, -3.0f);
    ps_viz_mesh_set_point(mesh, 1, 1, 2.0f);
    PS_CHECK(ps_viz_mesh_get_range(mesh, &lo, &hi));
    PS_CHECK(fabsf(lo - (-3.0f)) < 1e-5f);
    PS_CHECK(fabsf(hi - 5.0f) < 1e-5f);
    /* UI-44: shrinking overwritten extremes must update both bounds. */
    ps_viz_mesh_set_point(mesh, 1, 0, -1.0f);
    ps_viz_mesh_set_point(mesh, 0, 0, 0.0f);
    PS_CHECK(ps_viz_mesh_get_range(mesh, &lo, &hi));
    PS_CHECK(fabsf(lo - (-3.0f)) < 1e-5f);
    PS_CHECK(fabsf(hi - 2.0f) < 1e-5f);
    ps_viz_mesh_set_point(mesh, 0, 1, 0.5f);
    PS_CHECK(ps_viz_mesh_get_range(mesh, &lo, &hi));
    PS_CHECK(fabsf(lo - (-1.0f)) < 1e-5f);
    PS_CHECK(fabsf(hi - 2.0f) < 1e-5f);
    ps_viz_mesh_clear(mesh);
    PS_CHECK(!ps_viz_mesh_get_range(mesh, &lo, &hi));

    ps_viz_mesh_set_point(mesh, 0, 0, -0.5f);
    ps_viz_mesh_set_point(mesh, 1, 0, 0.5f);
    ps_viz_mesh_set_point(mesh, 0, 1, -0.5f);
    ps_viz_mesh_set_point(mesh, 1, 1, 0.5f);
    s_mesh_triangles = 0;
    lv_obj_set_send_draw_task_events(mesh, true);
    lv_obj_add_event_cb(mesh, mesh_triangle_cb, LV_EVENT_DRAW_TASK_ADDED, NULL);
    lv_obj_update_layout(parent);
    lv_refr_now(lv_display_get_default());
    PS_CHECK(s_mesh_triangles == 2);

    lv_obj_t *clamped = ps_viz_mesh_create(parent, 1, 99);
    PS_CHECK(clamped != NULL);
    if (clamped) {
        ps_viz_mesh_set_point(clamped, 0, 8, 1.0f);
        PS_CHECK(ps_viz_mesh_get_range(clamped, &lo, &hi));
        PS_CHECK(!ps_viz_mesh_get_range(NULL, &lo, &hi));
        lv_obj_delete(clamped);
    }
    lv_obj_delete(parent);
}

static void check_temp_dialog_targets(lv_obj_t *dialog) {
    static const char *const targets[] = {"1°", "5°", "10°", "PLA",    "PETG", "ABS",
                                          "1",  "0",  "<",   "Cancel", "Done", "X"};
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); i++)
        widget_check_target(dialog, targets[i]);
    widget_check_target_obj(widget_find_stepper(dialog, -1));
    widget_check_target_obj(widget_find_stepper(dialog, 1));
}

static int s_temp_apply_calls;
static float s_temp_apply_value;
static lv_obj_t *s_temp_apply_parent;
static uint32_t s_temp_apply_children_during_cb;

static void temp_apply_cb(float value, void *user_data) {
    (void)user_data;
    s_temp_apply_calls++;
    s_temp_apply_value = value;
    if (s_temp_apply_parent)
        s_temp_apply_children_during_cb = lv_obj_get_child_count(s_temp_apply_parent);
}

static void check_temp_dialog_widget(void) {
    lv_obj_t *parent = lv_obj_create(lv_screen_active());
    PS_CHECK(parent != NULL);
    if (!parent)
        return;
    lv_obj_set_size(parent, 532, 300);
    lv_obj_t *dialog = ps_temp_dialog_create(parent, "Temperature", 100.0f, temp_apply_cb, NULL);
    PS_CHECK(dialog != NULL);
    if (!dialog) {
        lv_obj_delete(parent);
        return;
    }
    lv_obj_update_layout(parent);
    PS_CHECK(widget_find_label(dialog, "100°C") != NULL);
    PS_CHECK(widget_find_label(dialog, ".") == NULL);
    check_temp_dialog_targets(dialog);

    /* UI-43: integer entry + decimal input rejected/normalized to display. */
    ps_temp_dialog_set_value(dialog, 0.0f);
    static const char *const digits[] = {"1", "2", "3"};
    for (size_t i = 0; i < sizeof(digits) / sizeof(digits[0]); i++) {
        lv_obj_t *key = widget_control(dialog, digits[i]);
        PS_CHECK(key != NULL);
        if (key)
            lv_obj_send_event(key, LV_EVENT_CLICKED, NULL);
    }
    PS_CHECK(fabsf(ps_temp_dialog_get_value(dialog) - 123.0f) < 1e-5f);
    PS_CHECK(widget_find_label(dialog, "123°C") != NULL);
    PS_CHECK(widget_find_label(dialog, "Apply 123°C") != NULL);
    ps_temp_dialog_set_value(dialog, 123.7f);
    PS_CHECK(fabsf(ps_temp_dialog_get_value(dialog) - 124.0f) < 1e-5f);
    PS_CHECK(widget_find_label(dialog, "124°C") != NULL);

    /* Stepper + hold behavior and bounds. */
    lv_obj_t *step = widget_control(dialog, "10°");
    lv_obj_t *minus = widget_find_stepper(dialog, -1);
    lv_obj_t *plus = widget_find_stepper(dialog, 1);
    PS_CHECK(step && minus && plus);
    if (step && minus && plus) {
        lv_obj_send_event(step, LV_EVENT_CLICKED, NULL);
        ps_temp_dialog_set_value(dialog, 100.0f);
        lv_obj_send_event(minus, LV_EVENT_PRESSED, NULL);
        PS_CHECK(ps_temp_dialog_get_value(dialog) == 90.0f);
        widget_advance_ms(85);
        PS_CHECK(ps_temp_dialog_get_value(dialog) == 80.0f);
        lv_obj_send_event(minus, LV_EVENT_RELEASED, NULL);
        widget_advance_ms(85);
        PS_CHECK(ps_temp_dialog_get_value(dialog) == 80.0f);
        lv_obj_send_event(plus, LV_EVENT_PRESSED, NULL);
        widget_advance_ms(85);
        lv_obj_send_event(plus, LV_EVENT_PRESS_LOST, NULL);
        PS_CHECK(ps_temp_dialog_get_value(dialog) == 100.0f);
        ps_temp_dialog_set_value(dialog, 1.0f);
        lv_obj_send_event(minus, LV_EVENT_PRESSED, NULL);
        PS_CHECK(ps_temp_dialog_get_value(dialog) == 0.0f);
        lv_obj_send_event(minus, LV_EVENT_RELEASED, NULL);
        ps_temp_dialog_set_value(dialog, 299.0f);
        lv_obj_send_event(plus, LV_EVENT_PRESSED, NULL);
        PS_CHECK(ps_temp_dialog_get_value(dialog) == 300.0f);
        lv_obj_send_event(plus, LV_EVENT_RELEASED, NULL);
    }

    /* Presets and apply call after dismissal. */
    static const struct {
        const char *name;
        float value;
    } presets[] = {{"PLA", 210.0f}, {"PETG", 240.0f}, {"ABS", 260.0f}};
    for (size_t i = 0; i < sizeof(presets) / sizeof(presets[0]); i++) {
        lv_obj_t *chip = widget_control(dialog, presets[i].name);
        PS_CHECK(chip != NULL);
        if (chip) {
            lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
            PS_CHECK(fabsf(ps_temp_dialog_get_value(dialog) - presets[i].value) < 1e-5f);
        }
    }
    PS_CHECK(widget_find_label(dialog, "Apply 260°C") != NULL);
    lv_obj_t *apply = widget_control(dialog, "Apply 260°C");
    PS_CHECK(apply != NULL);
    s_temp_apply_calls = 0;
    s_temp_apply_value = 0.0f;
    s_temp_apply_parent = parent;
    s_temp_apply_children_during_cb = 99;
    if (apply)
        lv_obj_send_event(apply, LV_EVENT_CLICKED, NULL);
    PS_CHECK(s_temp_apply_calls == 1);
    PS_CHECK(fabsf(s_temp_apply_value - 260.0f) < 1e-5f);
    PS_CHECK(s_temp_apply_children_during_cb == 0);
    PS_CHECK(lv_obj_get_child_count(parent) == 0);

    /* Cancel closes without applying. */
    s_temp_apply_calls = 0;
    dialog = ps_temp_dialog_create(parent, "Temperature", 50.0f, temp_apply_cb, NULL);
    PS_CHECK(dialog != NULL);
    if (dialog) {
        lv_obj_t *cancel = widget_control(dialog, "Cancel");
        PS_CHECK(cancel != NULL);
        if (cancel)
            lv_obj_send_event(cancel, LV_EVENT_CLICKED, NULL);
        PS_CHECK(lv_obj_get_child_count(parent) == 0);
        PS_CHECK(s_temp_apply_calls == 0);
    }
    s_temp_apply_parent = NULL;

    /* UI-30 compact mode: all targets remain >=48 px effective. */
    ps_ui_m3_tokens_set_compact(true);
    PS_CHECK(ps_ui_m3_compact());
    dialog = ps_temp_dialog_create(parent, "Temperature", 180.0f, temp_apply_cb, NULL);
    PS_CHECK(dialog != NULL);
    if (dialog) {
        lv_obj_update_layout(parent);
        PS_CHECK(widget_find_label(dialog, "180°C") != NULL);
        check_temp_dialog_targets(dialog);
        lv_obj_t *close = widget_control(dialog, "X");
        PS_CHECK(close != NULL);
        if (close)
            lv_obj_send_event(close, LV_EVENT_CLICKED, NULL);
        PS_CHECK(lv_obj_get_child_count(parent) == 0);
    }
    ps_ui_m3_tokens_set_compact(false);
    lv_obj_delete(parent);
}

static void check_compact_hitboxes(lv_obj_t *row, const char *name) {
    PS_CHECK(row != NULL);
    if (!row)
        return;

    lv_obj_update_layout(row);
    uint32_t count = lv_obj_get_child_count(row);
    PS_CHECK(count == 2);
    if (count != 2)
        return;

    lv_area_t hit[2];
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *button = lv_obj_get_child(row, (int32_t)i);
        lv_area_t visual, candidate;
        lv_obj_get_coords(button, &visual);
        lv_obj_get_click_area(button, &candidate);

        /* Probe centerlines and candidate corners to bound LVGL's accepted hit area. */
        hit[i] = visual;
        lv_point_t mid = {.x = (visual.x1 + visual.x2) / 2, .y = (visual.y1 + visual.y2) / 2};
        for (lv_point_t p = {.x = mid.x, .y = candidate.y1}; p.y <= candidate.y2; ++p.y) {
            if (lv_obj_hit_test(button, &p)) {
                hit[i].y1 = LV_MIN(hit[i].y1, p.y);
                hit[i].y2 = LV_MAX(hit[i].y2, p.y);
            }
        }
        for (lv_point_t p = {.x = candidate.x1, .y = mid.y}; p.x <= candidate.x2; ++p.x) {
            if (lv_obj_hit_test(button, &p)) {
                hit[i].x1 = LV_MIN(hit[i].x1, p.x);
                hit[i].x2 = LV_MAX(hit[i].x2, p.x);
            }
        }
        const lv_point_t corners[4] = {
            {.x = candidate.x1, .y = candidate.y1},
            {.x = candidate.x2, .y = candidate.y1},
            {.x = candidate.x1, .y = candidate.y2},
            {.x = candidate.x2, .y = candidate.y2},
        };
        for (size_t c = 0; c < 4; ++c) {
            if (!lv_obj_hit_test(button, &corners[c]))
                continue;
            hit[i].x1 = LV_MIN(hit[i].x1, corners[c].x);
            hit[i].x2 = LV_MAX(hit[i].x2, corners[c].x);
            hit[i].y1 = LV_MIN(hit[i].y1, corners[c].y);
            hit[i].y2 = LV_MAX(hit[i].y2, corners[c].y);
        }
        PS_CHECK(hit[i].y1 < visual.y1 && hit[i].y2 > visual.y2);
        PS_CHECK(hit[i].y2 - hit[i].y1 + 1 >= 48);
        lv_point_t edge = {.x = (visual.x1 + visual.x2) / 2, .y = hit[i].y1};
        PS_CHECK(lv_indev_search_obj(lv_screen_active(), &edge) == button);
        edge.y = hit[i].y2;
        PS_CHECK(lv_indev_search_obj(lv_screen_active(), &edge) == button);

        for (lv_obj_t *parent = row; parent; parent = lv_obj_get_parent(parent)) {
            lv_area_t bounds;
            lv_obj_get_coords(parent, &bounds);
            if (hit[i].x1 < bounds.x1 || hit[i].y1 < bounds.y1 || hit[i].x2 > bounds.x2 ||
                hit[i].y2 > bounds.y2) {
                fprintf(stderr, "%s: button %u extends outside an ancestor\n", name, i);
                PS_CHECK(false);
                break;
            }
        }
    }

    /* LVGL coordinates include both endpoints. */
    bool overlap = hit[0].x1 <= hit[1].x2 && hit[1].x1 <= hit[0].x2 && hit[0].y1 <= hit[1].y2 &&
                   hit[1].y1 <= hit[0].y2;
    if (overlap)
        fprintf(stderr, "%s: adjacent hitboxes overlap\n", name);
    PS_CHECK(!overlap);
}

static void check_tab_hitboxes(lv_obj_t *bar) {
    lv_obj_t *first = ps_ui_segment_item(bar, 0);
    lv_obj_t *second = ps_ui_segment_item(bar, 1);
    PS_CHECK(first != NULL && second != NULL);
    if (!first || !second)
        return;

    test_ui_advance_ms(20);
    lv_obj_update_layout(bar);
    lv_area_t a, b;
    lv_obj_get_coords(first, &a);
    lv_obj_get_coords(second, &b);
    PS_CHECK(a.x2 < b.x1);
    PS_CHECK(a.y2 - a.y1 + 1 >= 48);
    PS_CHECK(b.y2 - b.y1 + 1 >= 48);
    lv_point_t edge = {.x = a.x2, .y = a.y1};
    PS_CHECK(lv_indev_search_obj(lv_screen_active(), &edge) == first);
    edge = (lv_point_t){.x = b.x1, .y = b.y2};
    PS_CHECK(lv_indev_search_obj(lv_screen_active(), &edge) == second);
}

static void check_compact_control_hitboxes(void) {
    static const char *const labels[] = {"One", "Two"};
    lv_obj_t *parent = lv_obj_create(lv_screen_active());
    PS_CHECK(parent != NULL);
    if (!parent)
        return;
    lv_obj_remove_style_all(parent);
    lv_obj_set_size(parent, 532, 300);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_update_layout(parent);

    bool compact = ps_ui_m3_tokens_compact();
    ps_ui_m3_tokens_set_compact(true);
    check_tab_hitboxes(ps_ui_segment(parent, labels, 2, 0, NULL));
    check_tab_hitboxes(ps_ui_segment_compact(parent, labels, 2, 0, NULL));

    lv_obj_t *filter = ps_ui_m3_filter_bar_create(parent);
    PS_CHECK(filter != NULL);
    if (filter) {
        ps_ui_m3_filter_bar_add(filter, labels[0], true, NULL, NULL);
        ps_ui_m3_filter_bar_add(filter, labels[1], false, NULL, NULL);
        check_compact_hitboxes(filter, "Filter bar hitboxes");
    }

    lv_obj_t *dialog = ps_modal_open(parent, "Compact footer");
    PS_CHECK(dialog != NULL);
    if (dialog) {
        ps_modal_footer_button(dialog, "Cancel", PS_UI_M3_BUTTON_TEXT);
        lv_obj_t *apply = ps_modal_footer_button(dialog, "Apply", PS_UI_M3_BUTTON_FILLED);
        ps_modal_finish(dialog);
        lv_obj_t *footer = ps_ui_m3_modal_footer(dialog);
        check_compact_hitboxes(footer, "Modal footer hitboxes");
        PS_CHECK(apply != NULL);
        if (apply) {
            lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW_WRAP);
            lv_obj_set_flex_in_new_track(apply, true);
            check_compact_hitboxes(footer, "Wrapped modal footer hitboxes");
        }
    }

    ps_ui_m3_tokens_set_compact(compact);
    lv_obj_delete(parent);
}

void check_phase3b_widgets(void) {
    check_spool_widget();
    check_mesh_widget();
    check_temp_dialog_widget();
    check_compact_control_hitboxes();
}
