/*
 * Purpose: Material 3 connected tabs and stable-width filter chip bars.
 * Ownership: caller owns the parent tree; labels are copied by LVGL.
 * Thread/reentrancy: single LVGL thread only.
 * Allocation/lifetime: no component state outside LVGL objects and animations.
 * Related: m3e_inputs.h, m3e_tokens, m3e_motion.
 */
#include "m3e/m3e_inputs.h"

#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"

static void radius_exec(void *var, int32_t radius) {
    lv_obj_set_style_radius(var, radius, 0);
    lv_obj_set_style_radius(var, radius, LV_STATE_CHECKED);
}

static void radius_set(lv_obj_t *button, int32_t from, int32_t to, bool animate) {
    uint32_t duration = animate ? m3e_motion_duration(M3E_SPRING_SPATIAL, 200) : 0;
    lv_anim_delete(button, radius_exec);
    if (!duration || from == to) {
        radius_exec(button, to);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, button);
    lv_anim_set_exec_cb(&a, radius_exec);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_path_cb(&a, m3e_motion_path(M3E_SPRING_SPATIAL));
    if (!lv_anim_start(&a))
        radius_exec(button, to);
}

static lv_obj_t *bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_remove_style_all(bar);
    lv_obj_set_scrollable(bar, false);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return bar;
}

lv_obj_t *m3e_connected_group_create(lv_obj_t *parent) {
    lv_obj_t *bar = bar_create(parent);
    lv_obj_set_style_pad_column(bar, m3e_scale_px(3), 0);
    return bar;
}

static lv_obj_t *bar_button(lv_obj_t *bar, const char *label) {
    lv_obj_t *button = lv_button_create(bar);
    lv_obj_remove_style_all(button);
    lv_obj_set_scrollable(button, false);
    int32_t height = m3e_tokens_compact() ? 32 : 38;
    lv_obj_set_size(button, LV_SIZE_CONTENT, m3e_scale_px(height));
    lv_obj_set_ext_click_area(button, m3e_scale_px((48 - height) / 2));
    lv_obj_set_style_pad_hor(button, m3e_scale_px(8), 0);
    lv_obj_set_style_outline_width(button, m3e_scale_px(1), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_color(button, m3e_color(M3E_ROLE_OUTLINE), LV_STATE_FOCUS_KEY);
    lv_obj_t *text = m3e_label_create(button, label, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_translate_y(text, m3e_tokens_font_family() == M3E_FONT_MONO ? 0 : 1, 0);
    lv_obj_center(text);
    return button;
}

static void button_roles(lv_obj_t *button, m3e_role_t bg, m3e_role_t fg, bool checked) {
    lv_style_selector_t selector = checked ? LV_STATE_CHECKED : LV_STATE_DEFAULT;
    lv_obj_set_style_bg_color(button, m3e_color(bg), selector);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, selector);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    lv_obj_set_style_text_color(text, m3e_color(fg), selector);
}

static void button_state(lv_obj_t *button, bool checked) {
    lv_obj_set_state(button, LV_STATE_CHECKED, checked);
    lv_obj_set_state(lv_obj_get_child(button, 0), LV_STATE_CHECKED, checked);
}

static void connected_clicked(lv_event_t *event) {
    lv_obj_t *button = lv_event_get_current_target(event);
    if (!lv_obj_has_state(button, LV_STATE_DISABLED))
        m3e_connected_group_select(lv_obj_get_parent(button), lv_obj_get_index(button), true);
}

lv_obj_t *m3e_connected_group_add(lv_obj_t *bar, const char *label, bool selected,
                                  lv_event_cb_t clicked, void *user_data) {
    lv_obj_t *button = bar_button(bar, label);
    button_roles(button, M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER, false);
    button_roles(button, M3E_ROLE_PRIMARY, M3E_ROLE_ON_PRIMARY, true);
    button_state(button, selected);
    radius_exec(button, m3e_scale_px(selected ? 20 : 8));
    lv_obj_add_event_cb(button, connected_clicked, LV_EVENT_CLICKED, NULL);
    if (clicked)
        lv_obj_add_event_cb(button, clicked, LV_EVENT_CLICKED, user_data);
    return button;
}

void m3e_connected_group_select(lv_obj_t *bar, uint32_t active, bool animate) {
    if (!bar || active >= lv_obj_get_child_count(bar))
        return;
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); ++i) {
        lv_obj_t *button = lv_obj_get_child(bar, (int32_t)i);
        bool selected = i == active;
        int32_t previous = lv_obj_get_style_radius(button, 0);
        button_state(button, selected);
        radius_set(button, previous, m3e_scale_px(selected ? 20 : 8), animate);
    }
}

lv_obj_t *m3e_filter_bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = bar_create(parent);
    m3e_style_apply_bg(bar, M3E_ROLE_SURFACE_LOW);
    lv_obj_set_style_border_width(bar, 1, 0);
    lv_obj_set_style_border_color(bar, m3e_color(M3E_ROLE_OUTLINE_VARIANT), 0);
    lv_obj_set_style_border_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bar, m3e_scale_px(16), 0);
    lv_obj_set_style_pad_all(bar, m3e_scale_px(4), 0);
    lv_obj_set_style_pad_column(bar, m3e_scale_px(4), 0);
    return bar;
}

static void filter_changed(lv_event_t *event) {
    lv_obj_t *button = lv_event_get_current_target(event);
    bool checked = lv_obj_has_state(button, LV_STATE_CHECKED);
    lv_obj_set_state(lv_obj_get_child(button, 0), LV_STATE_CHECKED, checked);
    radius_set(button, lv_obj_get_style_radius(button, 0), m3e_scale_px(checked ? 8 : 20), true);
}

lv_obj_t *m3e_filter_bar_add(lv_obj_t *bar, const char *label, bool checked, lv_event_cb_t changed,
                             void *user_data) {
    lv_obj_t *button = bar_button(bar, label);
    lv_obj_set_checkable(button, true);
    lv_obj_set_width(button, 0);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    lv_obj_set_width(text, LV_PCT(100));
    lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
    button_roles(button, M3E_ROLE_SURFACE_LOW, M3E_ROLE_ON_SURFACE_VARIANT, false);
    button_roles(button, M3E_ROLE_PRIMARY_CONTAINER, M3E_ROLE_ON_PRIMARY_CONTAINER, true);
    button_state(button, checked);
    radius_exec(button, m3e_scale_px(checked ? 8 : 20));
    lv_obj_add_event_cb(button, filter_changed, LV_EVENT_VALUE_CHANGED, NULL);
    if (changed)
        lv_obj_add_event_cb(button, changed, LV_EVENT_VALUE_CHANGED, user_data);
    return button;
}
