/*
 * Purpose: Implements shared container, card, label, and subject-binding helpers.
 * Ownership: Creates LVGL children under the caller's parent.
 * Threading: Single UI thread only.
 * Lifetime: Borrowed object pointers; no heap beyond LVGL objects.
 * Related: ui/ps_ui_util.h, ui/ps_ui_m3.h
 */
#include "ui/ps_ui_util.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_ui_widgets.h"

void ps_ui_label_set_if_changed(lv_obj_t *label, const char *text) {
    const char *before = label ? lv_label_get_text(label) : NULL;
    if (label && (!before || strcmp(before, text) != 0))
        lv_label_set_text(label, text);
}

lv_obj_t *ps_ui_row(lv_obj_t *parent) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_transparent(row);
    return row;
}

lv_obj_t *ps_ui_col(lv_obj_t *parent) {
    lv_obj_t *col = lv_obj_create(parent);
    lv_obj_set_scrollable(col, false);
    lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_transparent(col);
    return col;
}

static const lv_style_const_prop_t s_transparent_props[] = {
    LV_STYLE_CONST_BG_OPA(LV_OPA_TRANSP),
    LV_STYLE_CONST_BORDER_WIDTH(0),
    LV_STYLE_CONST_PAD_LEFT(0),
    LV_STYLE_CONST_PAD_RIGHT(0),
    LV_STYLE_CONST_PAD_TOP(0),
    LV_STYLE_CONST_PAD_BOTTOM(0),
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_transparent_style, s_transparent_props);

void ps_ui_transparent(lv_obj_t *obj) {
    if (!obj)
        return;
    lv_obj_remove_local_style_prop(obj, LV_STYLE_BG_OPA, 0);
    lv_obj_remove_local_style_prop(obj, LV_STYLE_BORDER_WIDTH, 0);
    lv_obj_remove_local_style_prop(obj, LV_STYLE_PAD_LEFT, 0);
    lv_obj_remove_local_style_prop(obj, LV_STYLE_PAD_RIGHT, 0);
    lv_obj_remove_local_style_prop(obj, LV_STYLE_PAD_TOP, 0);
    lv_obj_remove_local_style_prop(obj, LV_STYLE_PAD_BOTTOM, 0);
    lv_obj_add_style(obj, &s_transparent_style, 0);
}

static void apply_pad_all(lv_obj_t *obj, int32_t value) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, value, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, value, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, value, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, value, 0);
}

static void apply_pad_hor(lv_obj_t *obj, int32_t value) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, value, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, value, 0);
}

static void apply_pad_ver(lv_obj_t *obj, int32_t value) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, value, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, value, 0);
}

void ps_ui_pad(lv_obj_t *obj, int32_t all, int32_t row_gap, int32_t col_gap) {
    if (!obj)
        return;
    apply_pad_all(obj, all);
    ps_ui_m3_num(obj, LV_STYLE_PAD_ROW, row_gap, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_COLUMN, col_gap, 0);
}

void ps_ui_pad_horizontal(lv_obj_t *obj, int32_t padding) {
    if (!obj)
        return;
    apply_pad_hor(obj, padding);
}

void ps_ui_scrollbar_gutter(lv_obj_t *obj) {
    int32_t gutter;
    if (!obj)
        return;
    gutter = lv_obj_get_style_width(obj, LV_PART_SCROLLBAR);
    if (lv_obj_get_style_base_dir(obj, LV_PART_SCROLLBAR) == LV_BASE_DIR_RTL)
        gutter += lv_obj_get_style_pad_left(obj, LV_PART_SCROLLBAR);
    else
        gutter += lv_obj_get_style_pad_right(obj, LV_PART_SCROLLBAR);
    if (gutter > 0) {
        if (lv_obj_get_style_base_dir(obj, LV_PART_SCROLLBAR) == LV_BASE_DIR_RTL)
            ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, gutter, LV_PART_MAIN);
        else
            ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, gutter, LV_PART_MAIN);
    }
}

void ps_ui_min_height(lv_obj_t *obj, int32_t height) {
    if (!obj)
        return;
    ps_ui_m3_num(obj, LV_STYLE_MIN_HEIGHT, height, 0);
}

ps_card_parts ps_ui_card(lv_obj_t *parent, const char *title, ps_ui_m3_card_variant_t variant) {
    ps_card_parts parts = {0};
    parts.card = ps_ui_m3_card_create(parent, variant);
    lv_obj_set_clickable(parts.card, true);
    parts.header = ps_ui_m3_card_header(parts.card);
    parts.body = ps_ui_m3_card_body(parts.card);
    if (parts.body) {
        lv_obj_set_clickable(parts.body, true);
        lv_obj_set_event_bubble(parts.body, true);
    }
    parts.footer = ps_ui_m3_card_footer(parts.card);
    if (title)
        ps_ui_m3_card_set_title(parts.card, title);
    lv_obj_set_flex_grow(parts.body, 0);
    return parts;
}

void ps_ui_card_fill(ps_card_parts *parts) {
    if (parts && parts->body)
        lv_obj_set_flex_grow(parts->body, 1);
}

lv_obj_t *ps_ui_label(lv_obj_t *parent, const char *text, ps_ui_m3_text_role_t text_role,
                      ps_ui_m3_role_t color_role) {
    return ps_ui_m3_label_create(parent, text ? text : "", text_role, color_role);
}

lv_obj_t *ps_ui_bind_int(lv_obj_t *parent, lv_subject_t *subject, const char *fmt,
                         ps_ui_m3_text_role_t text_role, ps_ui_m3_role_t color_role) {
    lv_obj_t *label = ps_ui_label(parent, "", text_role, color_role);
    lv_label_bind_text(label, subject, fmt);
    return label;
}

lv_obj_t *ps_ui_bind_str(lv_obj_t *parent, lv_subject_t *subject, ps_ui_m3_text_role_t text_role,
                         ps_ui_m3_role_t color_role) {
    lv_obj_t *label = ps_ui_label(parent, "", text_role, color_role);
    lv_label_bind_text(label, subject, NULL);
    return label;
}

static void temp_text(char *out, size_t cap, int32_t value) {
    if (!out || cap == 0)
        return;
    if (value < 0)
        snprintf(out, cap, "--");
    else
        snprintf(out, cap, "%d\xC2\xB0", (int)value);
}

static void bind_temp_observer(lv_observer_t *observer, lv_subject_t *subject) {
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    char text[16];
    if (!label || !subject)
        return;
    temp_text(text, sizeof(text), lv_subject_get_int(subject));
    ps_ui_label_set_if_changed(label, text);
}

void ps_ui_bind_temp_label(lv_obj_t *label, lv_subject_t *subject) {
    if (!label || !subject)
        return;
    if (lv_subject_add_observer_obj(subject, bind_temp_observer, label, NULL))
        return;
    char text[16];
    temp_text(text, sizeof(text), lv_subject_get_int(subject));
    ps_ui_label_set_if_changed(label, text);
}

lv_obj_t *ps_ui_bind_temp(lv_obj_t *parent, lv_subject_t *subject, ps_ui_m3_text_role_t text_role,
                          ps_ui_m3_role_t color_role) {
    lv_obj_t *label = ps_ui_label(parent, "--", text_role, color_role);
    ps_ui_bind_temp_label(label, subject);
    return label;
}

lv_obj_t *ps_ui_caption(lv_obj_t *parent, const char *text, ps_ui_m3_role_t color_role) {
    return ps_ui_m3_label_create(parent, text, PS_UI_M3_TEXT_LABEL, color_role);
}

void ps_ui_text_center(lv_obj_t *obj) {
    if (obj)
        ps_ui_m3_num(obj, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
}

void ps_ui_dense(lv_obj_t *obj) {
    if (!obj)
        return;
    const lv_font_t *font = ps_ui_m3_font_resolve(ps_ui_m3_font_base(14));
    ps_ui_m3_num(obj, LV_STYLE_MIN_HEIGHT, 0, 0);
    ps_ui_m3_num(obj, LV_STYLE_MIN_WIDTH, 0, 0);
    apply_pad_ver(obj, ps_ui_m3_scale_px(4));
    apply_pad_hor(obj, ps_ui_m3_scale_px(8));
    if (!font)
        return;
    ps_ui_m3_ptr(obj, LV_STYLE_TEXT_FONT, font, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *child = lv_obj_get_child(obj, (int32_t)i);
        if (child && lv_obj_check_type(child, &lv_label_class))
            ps_ui_m3_ptr(child, LV_STYLE_TEXT_FONT, font, 0);
    }
}

void ps_ui_text_font(lv_obj_t *obj, const lv_font_t *font) {
    const lv_font_t *resolved = ps_ui_m3_font_resolve(font);
    if (obj && resolved)
        ps_ui_m3_ptr(obj, LV_STYLE_TEXT_FONT, resolved, 0);
}

void ps_ui_button_fit(lv_obj_t *button) {
    if (!button)
        return;
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (!label)
        return;
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_m3_num(label, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
}

lv_obj_t *ps_ui_dot(lv_obj_t *parent, ps_ui_m3_role_t role, int32_t size) {
    lv_obj_t *dot = lv_obj_create(parent);
    lv_obj_set_clickable(dot, false);
    lv_obj_set_size(dot, size, size);
    lv_obj_set_scrollable(dot, false);
    ps_ui_m3_num(dot, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
    ps_ui_m3_role(dot, LV_STYLE_BG_COLOR, role, 0);
    ps_ui_m3_num(dot, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(dot, LV_STYLE_BORDER_WIDTH, 0, 0);
    apply_pad_all(dot, 0);
    return dot;
}

void ps_ui_color_swatch_set(lv_obj_t *swatch, uint32_t rgb) {
    if (!swatch)
        return;
    uint32_t shown = rgb;
    if (rgb) {
        uint32_t r = (rgb >> 16) & 0xFFu;
        uint32_t g = (rgb >> 8) & 0xFFu;
        uint32_t b = rgb & 0xFFu;
        uint32_t peak = r > g ? r : g;
        if (b > peak)
            peak = b;
        if (ps_ui_m3_dark() && peak < 0x40u)
            shown = ps_ui_m3_lighten_rgb(rgb, 0.28f);
        ps_ui_m3_rgb(swatch, LV_STYLE_BG_COLOR, shown, 0);
    } else {
        ps_ui_m3_role(swatch, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_OUTLINE, 0);
    }
    ps_ui_m3_num(swatch, LV_STYLE_BORDER_WIDTH, 1, 0);
    ps_ui_m3_role(swatch, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    ps_ui_m3_num(swatch, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
}

lv_obj_t *ps_ui_color_swatch(lv_obj_t *parent, uint32_t rgb, int32_t size) {
    lv_obj_t *swatch = ps_ui_dot(parent, PS_UI_M3_ROLE_OUTLINE, size);
    ps_ui_m3_role(swatch, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    ps_ui_m3_num(swatch, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
    ps_ui_color_swatch_set(swatch, rgb);
    return swatch;
}

void ps_ui_input_style(lv_obj_t *textarea) {
    if (!textarea)
        return;
    lv_obj_set_height(textarea, ps_ui_m3_scale_px(48));
    ps_ui_text_font(textarea, ps_ui_m3_font_base(14));
    ps_ui_m3_role(textarea, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH, 0);
    ps_ui_m3_num(textarea, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_role(textarea, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE, 0);
    ps_ui_m3_role(textarea, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE_VARIANT,
                  LV_PART_TEXTAREA_PLACEHOLDER);
    ps_ui_m3_role(textarea, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    ps_ui_m3_num(textarea, LV_STYLE_BORDER_WIDTH, 1, 0);
    ps_ui_m3_num(textarea, LV_STYLE_RADIUS, ps_ui_m3_shape_radius(PS_UI_M3_SHAPE_SM), 0);
    apply_pad_hor(textarea, ps_ui_m3_space(2));
}

void ps_ui_compact_button(lv_obj_t *button, int32_t size) {
    if (!button)
        return;
    ps_ui_m3_num(button, LV_STYLE_MIN_WIDTH, 0, 0);
    apply_pad_hor(button, 0);
    lv_obj_set_size(button, size, size);
}

static const lv_style_const_prop_t s_single_line_props[] = {
    LV_STYLE_CONST_TEXT_ALIGN(LV_TEXT_ALIGN_LEFT),
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_single_line_style, s_single_line_props);

static void single_line_style(lv_obj_t *label) {
    lv_obj_remove_local_style_prop(label, LV_STYLE_TEXT_ALIGN, 0);
    lv_obj_add_style(label, &s_single_line_style, 0);
}

void ps_ui_single_line(lv_obj_t *label) {
    if (!label)
        return;
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    single_line_style(label);
}

void ps_ui_fit(lv_obj_t *label) {
    const lv_font_t *font;
    if (!label)
        return;
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, LV_PCT(100));
    single_line_style(label);
    /* A single line height keeps DOT ellipsis from wrapping into clipped lines. */
    font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    if (font)
        lv_obj_set_height(label, lv_font_get_line_height(font));
}

void ps_modal_close_cb(lv_event_t *event) {
    ps_ui_m3_modal_close(lv_event_get_user_data(event));
}

lv_obj_t *ps_overlay_create_root(lv_obj_t *layer) {
    lv_obj_t *root = lv_obj_create(layer);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(root, false);
    lv_obj_set_clickable(root, true);
    return root;
}

lv_obj_t *ps_ui_empty_state(lv_obj_t *parent, const char *text) {
    lv_obj_t *box = ps_ui_col(parent);
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_flex_grow(box, 1);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *label = ps_ui_label(box, text, PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    ps_ui_text_center(label);
    return label;
}
