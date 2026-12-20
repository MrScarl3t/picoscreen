/* See ps_shell_estop.h. */
#include "ui/ps_shell_estop.h"
#include "ui/ps_ui_util.h"

#include "m3e/m3e_button.h"
#include "m3e/m3e_icon.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_modals.h"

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
    lv_obj_set_size(oct, m3e_scale_px(16), m3e_scale_px(16));
    lv_obj_set_scrollable(oct, false);
    lv_obj_set_clickable(oct, false);
    lv_obj_set_event_bubble(oct, true);
    lv_obj_set_style_bg_opa(oct, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(oct, m3e_scale_px(2), 0);
    lv_obj_set_style_border_opa(oct, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(oct, m3e_color(M3E_ROLE_ON_ERROR), 0);
    lv_obj_set_style_radius(oct, m3e_scale_px(5), 0);
    lv_obj_set_style_pad_all(oct, 0, 0);
    return oct;
}

lv_obj_t *ps_shell_build_estop(lv_obj_t *parent, bool full_width, bool narrow) {
    lv_obj_t *btn = m3e_button_create(parent, "", M3E_BUTTON_ESTOP);
    lv_obj_t *placeholder = lv_obj_get_child(btn, 0);
    if (placeholder)
        lv_obj_delete(placeholder);
    if (full_width)
        lv_obj_set_width(btn, LV_PCT(100));
    else
        lv_obj_set_size(btn, m3e_scale_px(96), m3e_scale_px(44));
    lv_obj_set_height(btn, narrow ? m3e_scale_px(36) : m3e_scale_px(44));
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(btn, 0, m3e_scale_px(1), 0);
    lv_obj_set_style_min_width(btn, 0, 0);
    lv_obj_set_style_min_height(btn, 0, 0);
    estop_glyph(btn);
    if (!narrow) {
        lv_obj_t *label = m3e_label_create(btn, "E-STOP", M3E_TEXT_LABEL, M3E_ROLE_ON_ERROR);
        lv_obj_set_clickable(label, false);
        lv_obj_set_event_bubble(label, true);
        ps_ui_text_font(label, &lv_font_montserrat_10);
    }
    lv_obj_set_style_radius(btn, m3e_scale_px(12), 0);
    lv_obj_add_event_cb(btn, estop_pressed, LV_EVENT_CLICKED, NULL);
    lv_obj_set_ext_click_area(btn, m3e_scale_px(4));
    return btn;
}
