/* See ps_shell_estop.h. */
#include "ui/ps_shell_estop.h"
#include "ui/ps_ui_util.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_m3.h"
#include "ui/screens/ps_modals.h"
#include "ui/widgets/ps_ui_widgets.h"

static void estop_pressed(lv_event_t *e) {
    (void)e;
    const ps_ui_model *model = ps_ui_model_get();
    if (!model || model->link_state != PS_LINK_LIVE) {
        ps_modal_estop_offline(ps_ui_layer());
        return;
    }
    ps_estop_mode mode = PS_ESTOP_PROMPT;
    if (model->estop_mode == (int32_t)PS_ESTOP_SAFE)
        mode = PS_ESTOP_SAFE;
    else if (model->estop_mode == (int32_t)PS_ESTOP_HARD)
        mode = PS_ESTOP_HARD;
    (void)ps_ui_intent_submit(ps_intent_estop(mode));
}

static void estop_draw_glyph(lv_event_t *event) {
    lv_obj_t *glyph = lv_event_get_current_target(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(glyph, &area);

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_obj_get_style_text_color(glyph, LV_PART_MAIN);
    line.width = ps_ui_m3_scale_px(2);
    line.round_start = true;
    line.round_end = true;
    int32_t left = area.x1 + line.width / 2;
    int32_t right = area.x2 - line.width / 2;
    int32_t top = area.y1 + line.width / 2;
    int32_t bottom = area.y2 - line.width / 2;
    int32_t corner = (right - left) / 3;
    const lv_point_t points[] = {
        {left + corner, top},     {right - corner, top},    {right, top + corner},
        {right, bottom - corner}, {right - corner, bottom}, {left + corner, bottom},
        {left, bottom - corner},  {left, top + corner},     {left + corner, top},
    };
    for (size_t i = 0; i + 1 < sizeof(points) / sizeof(points[0]); i++) {
        line.p1.x = points[i].x;
        line.p1.y = points[i].y;
        line.p2.x = points[i + 1].x;
        line.p2.y = points[i + 1].y;
        lv_draw_line(layer, &line);
    }

    lv_draw_rect_dsc_t stop;
    lv_draw_rect_dsc_init(&stop);
    stop.bg_color = line.color;
    int32_t inset = lv_area_get_width(&area) / 3;
    lv_area_increase(&area, -inset, -inset);
    lv_draw_rect(layer, &stop, &area);
}

static void estop_glyph(lv_obj_t *parent) {
    lv_obj_t *glyph = lv_obj_create(parent);
    if (!glyph)
        return;
    lv_obj_set_size(glyph, ps_ui_m3_scale_px(18), ps_ui_m3_scale_px(18));
    lv_obj_set_scrollable(glyph, false);
    lv_obj_set_clickable(glyph, false);
    lv_obj_set_event_bubble(glyph, true);
    ps_ui_m3_num(glyph, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(glyph, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_role(glyph, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_ERROR, 0);
    lv_obj_add_event_cb(glyph, estop_draw_glyph, LV_EVENT_DRAW_MAIN, NULL);
}

lv_obj_t *ps_shell_build_estop(lv_obj_t *parent, bool full_width, bool narrow) {
    lv_obj_t *btn = ps_ui_m3_button_create(parent, "", PS_UI_M3_BUTTON_ESTOP);
    lv_obj_t *placeholder = lv_obj_get_child(btn, 0);
    if (placeholder)
        lv_obj_delete(placeholder);
    if (full_width)
        lv_obj_set_width(btn, LV_PCT(100));
    else
        lv_obj_set_size(btn, ps_ui_m3_scale_px(96), ps_ui_m3_scale_px(44));
    lv_obj_set_height(btn, narrow ? ps_ui_m3_scale_px(36) : ps_ui_m3_scale_px(44));
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(btn, 0, ps_ui_m3_scale_px(1), 0);
    ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_MIN_HEIGHT, 0, 0);
    estop_glyph(btn);
    if (!narrow) {
        lv_obj_t *label =
            ps_ui_m3_label_create(btn, "E-STOP", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_ERROR);
        lv_obj_set_clickable(label, false);
        lv_obj_set_event_bubble(label, true);
        ps_ui_text_font(label, ps_ui_m3_font_base(10));
    }
    ps_ui_m3_num(btn, LV_STYLE_RADIUS, ps_ui_m3_scale_px(12), 0);
    lv_obj_add_event_cb(btn, estop_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_set_ext_click_area(btn, ps_ui_m3_scale_px(4));
    return btn;
}
