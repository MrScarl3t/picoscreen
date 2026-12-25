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

static lv_obj_t *estop_glyph(lv_obj_t *parent) {
    lv_obj_t *oct = lv_obj_create(parent);
    lv_obj_set_size(oct, ps_ui_m3_scale_px(16), ps_ui_m3_scale_px(16));
    lv_obj_set_scrollable(oct, false);
    lv_obj_set_clickable(oct, false);
    lv_obj_set_event_bubble(oct, true);
    ps_ui_m3_num(oct, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(oct, LV_STYLE_BORDER_WIDTH, ps_ui_m3_scale_px(2), 0);
    ps_ui_m3_num(oct, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_role(oct, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_ON_ERROR, 0);
    ps_ui_m3_num(oct, LV_STYLE_RADIUS, ps_ui_m3_scale_px(5), 0);
    ps_ui_m3_num(oct, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(oct, LV_STYLE_PAD_BOTTOM, 0, 0);
    ps_ui_m3_num(oct, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(oct, LV_STYLE_PAD_RIGHT, 0, 0);
    return oct;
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
