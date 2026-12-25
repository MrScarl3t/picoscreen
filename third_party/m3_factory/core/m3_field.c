#include "m3_field.h"

static int32_t max_i32(int32_t a, int32_t b) {
    return a > b ? a : b;
}

static int32_t min_i32(int32_t a, int32_t b) {
    return a < b ? a : b;
}

static void fill_filled(lv_layer_t *layer, const lv_area_t *area, m3_density_t density,
                        const m3_field_paint_t *paint) {
    if (paint->fill_opa == LV_OPA_TRANSP)
        return;
    const int32_t radius = m3_dp(density, (float)M3_FIELD_FILLED_TOP_RADIUS_DP);
    const lv_color_t blended = paint->fill_opa < LV_OPA_COVER
                                   ? lv_color_mix(paint->fill, paint->surface, paint->fill_opa)
                                   : paint->fill;

    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = blended;
    rect.bg_opa = LV_OPA_COVER;
    rect.radius = radius;
    lv_draw_rect(layer, &rect, area);

    /* Square off the bottom corners while keeping the 4 dp top silhouette. */
    if (radius > 0) {
        lv_area_t bottom = *area;
        bottom.y1 = max_i32(area->y1, area->y2 - radius + 1);
        rect.radius = 0;
        lv_draw_rect(layer, &rect, &bottom);
    }
}

static void underline_filled(lv_layer_t *layer, const lv_area_t *area, m3_density_t density,
                             const m3_field_paint_t *paint) {
    if (!paint->show_underline || paint->underline_opa == LV_OPA_TRANSP)
        return;
    const int32_t width =
        max_i32(1, m3_dp(density, (float)(paint->stroke_dp > 0 ? paint->stroke_dp : 1)));
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = paint->underline;
    rect.bg_opa = paint->underline_opa;
    rect.radius = 0;
    lv_area_t line = *area;
    line.y1 = area->y2 - width + 1;
    line.y2 = area->y2;
    lv_draw_rect(layer, &rect, &line);
}

static void outline_segment(lv_layer_t *layer, lv_draw_line_dsc_t *line, int32_t x1, int32_t y1,
                            int32_t x2, int32_t y2) {
    if (x1 == x2 && y1 == y2)
        return;
    line->p1.x = (lv_value_precise_t)x1;
    line->p1.y = (lv_value_precise_t)y1;
    line->p2.x = (lv_value_precise_t)x2;
    line->p2.y = (lv_value_precise_t)y2;
    lv_draw_line(layer, line);
}

static void draw_outlined(lv_layer_t *layer, const lv_area_t *area, m3_density_t density,
                          const m3_field_paint_t *paint) {
    if (paint->stroke_opa == LV_OPA_TRANSP)
        return;
    const int32_t stroke_dp = paint->stroke_dp > 0 ? paint->stroke_dp : 1;
    const int32_t stroke = max_i32(1, m3_dp(density, (float)stroke_dp));
    int32_t radius = max_i32(stroke, m3_dp(density, (float)M3_FIELD_OUTLINED_RADIUS_DP));
    const int32_t width = lv_area_get_width(area);
    const int32_t height = lv_area_get_height(area);
    if (width <= 2 * radius || height <= 2 * radius) {
        lv_draw_rect_dsc_t rect;
        lv_draw_rect_dsc_init(&rect);
        rect.bg_opa = LV_OPA_TRANSP;
        rect.border_width = (uint16_t)stroke;
        rect.border_color = paint->stroke;
        rect.border_opa = paint->stroke_opa;
        rect.radius = radius;
        lv_draw_rect(layer, &rect, area);
        return;
    }

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = (uint16_t)stroke;
    line.color = paint->stroke;
    line.opa = paint->stroke_opa;

    const int32_t left = area->x1 + stroke / 2;
    const int32_t right = area->x2 - (stroke - 1) / 2;
    const int32_t top = area->y1 + stroke / 2;
    const int32_t bottom = area->y2 - (stroke - 1) / 2;
    const int32_t start = area->x1 + radius;
    const int32_t end = area->x2 - radius;

    if (paint->notch_right > paint->notch_left) {
        const int32_t gap_left = max_i32(start, min_i32(end, paint->notch_left));
        const int32_t gap_right = max_i32(gap_left, min_i32(end, paint->notch_right));
        outline_segment(layer, &line, start, top, gap_left, top);
        outline_segment(layer, &line, gap_right, top, end, top);
    } else {
        outline_segment(layer, &line, start, top, end, top);
    }
    outline_segment(layer, &line, start, bottom, end, bottom);
    outline_segment(layer, &line, left, area->y1 + radius, left, area->y2 - radius);
    outline_segment(layer, &line, right, area->y1 + radius, right, area->y2 - radius);

    lv_draw_arc_dsc_t corner;
    lv_draw_arc_dsc_init(&corner);
    corner.width = (uint16_t)stroke;
    corner.radius = (uint16_t)radius;
    corner.color = paint->stroke;
    corner.opa = paint->stroke_opa;
    corner.center.x = start;
    corner.center.y = area->y1 + radius;
    corner.start_angle = 180;
    corner.end_angle = 270;
    lv_draw_arc(layer, &corner);
    corner.center.x = end;
    corner.start_angle = 270;
    corner.end_angle = 360;
    lv_draw_arc(layer, &corner);
    corner.center.y = area->y2 - radius;
    corner.start_angle = 0;
    corner.end_angle = 90;
    lv_draw_arc(layer, &corner);
    corner.center.x = start;
    corner.start_angle = 90;
    corner.end_angle = 180;
    lv_draw_arc(layer, &corner);
}

void m3_field_draw(lv_layer_t *layer, const lv_area_t *area, m3_density_t density,
                   const m3_field_paint_t *paint) {
    if (layer == NULL || area == NULL || paint == NULL)
        return;
    if (paint->variant == M3_FIELD_FILLED) {
        fill_filled(layer, area, density, paint);
        underline_filled(layer, area, density, paint);
        return;
    }
    draw_outlined(layer, area, density, paint);
}

void m3_field_apply_label(lv_obj_t *label, m3_density_t density, bool floating) {
    if (label == NULL)
        return;
    m3_type_apply(label, density, floating ? M3_BODY_SMALL : M3_BODY_LARGE, false);
}

int32_t m3_field_top_room(m3_density_t density, const lv_font_t *floating_font) {
    const int32_t line = floating_font != NULL ? lv_font_get_line_height(floating_font) : 0;
    return (line + 1) / 2 + m3_dp(density, 1.0F);
}

int32_t m3_field_rest_label_y(const lv_font_t *font, int32_t face_height) {
    const int32_t line = font != NULL ? lv_font_get_line_height(font) : 0;
    return (face_height - line) / 2;
}

int32_t m3_field_float_label_y(const lv_font_t *floating_font, bool outlined) {
    if (!outlined || floating_font == NULL)
        return 0;
    return -lv_font_get_line_height(floating_font) / 2;
}

void m3_field_notch_from_label(lv_obj_t *label, const lv_area_t *area, m3_density_t density,
                               bool raised, int32_t *notch_left, int32_t *notch_right) {
    if (notch_left == NULL || notch_right == NULL)
        return;
    *notch_left = 0;
    *notch_right = 0;
    if (label == NULL || area == NULL || !raised)
        return;
    const char *text = lv_label_get_text(label);
    if (text == NULL || text[0] == '\0')
        return;
    lv_point_t size;
    lv_text_get_size(&size, text, lv_obj_get_style_text_font(label, LV_PART_MAIN),
                     lv_obj_get_style_text_letter_space(label, LV_PART_MAIN), 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_EXPAND);
    const int32_t pad = m3_dp(density, 4.0F);
    *notch_left = area->x1 + lv_obj_get_x(label) - pad;
    *notch_right = *notch_left + size.x + 2 * pad;
}

void m3_field_allow_overflow(lv_obj_t *field) {
    if (field == NULL)
        return;
    lv_obj_set_overflow_visible(field, true);
    for (lv_obj_t *ancestor = lv_obj_get_parent(field); ancestor != NULL;
         ancestor = lv_obj_get_parent(ancestor)) {
        if (lv_obj_is_scrollable(ancestor))
            break;
        if (lv_obj_get_style_clip_corner(ancestor, LV_PART_MAIN))
            break;
        lv_obj_set_overflow_visible(ancestor, true);
        if (lv_obj_get_parent(ancestor) == NULL)
            break;
    }
}

lv_color_t m3_field_accent(const m3_colors_t *colors, bool error, bool focused, bool disabled) {
    if (colors == NULL)
        return lv_color_black();
    if (disabled)
        return colors->on_surface;
    if (error)
        return colors->error;
    return focused ? colors->primary : colors->outline;
}

lv_color_t m3_field_prefix_color(const m3_colors_t *colors, bool error, bool disabled) {
    if (colors == NULL)
        return lv_color_black();
    if (disabled)
        return colors->on_surface;
    return error ? colors->error : colors->on_surface_variant;
}

const char *m3_field_secure_mask_utf8(void) {
    return M3_FIELD_SECURE_MASK;
}
