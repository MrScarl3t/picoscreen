/*
 * Purpose: segmented pill bars, chip labels, and pill surface helpers.
 * Ownership: creates children of the caller's parent; caller owns the tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: borrowed LVGL object pointers; no module state.
 * Related: ui/ps_ui_util.h, libs/m3e/m3e_inputs.h
 */
#include "ui/ps_ui_util.h"

#include "m3e/m3e_inputs.h"
#include "m3e/m3e_motion.h"
#include "ui/ps_ui.h"

static const lv_style_const_prop_t s_chip_props[] = {
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER),
    LV_STYLE_CONST_BORDER_WIDTH(0),
    LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE),
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_chip_style, s_chip_props);

lv_obj_t *ps_ui_chip(lv_obj_t *parent, const char *text, m3e_role_t bg_role, m3e_role_t fg_role) {
    lv_obj_t *chip = m3e_label_create(parent, text, M3E_TEXT_LABEL, fg_role);
    lv_obj_add_style(chip, m3e_bg_style(bg_role), 0);
    lv_obj_add_style(chip, &s_chip_style, 0);
    lv_obj_set_style_pad_hor(chip, m3e_space(2), 0);
    lv_obj_set_style_pad_ver(chip, m3e_space(1), 0);
    return chip;
}

lv_obj_t *ps_ui_segment(lv_obj_t *parent, const char *const *labels, uint32_t count,
                        uint32_t active, lv_event_cb_t cb) {
    lv_obj_t *bar = m3e_chip_bar_create(parent);
    if (!bar)
        return NULL;
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *chip = m3e_chip_bar_add(bar, labels[i], i == active, cb, (void *)(intptr_t)i);
        if (!chip)
            continue;
        /* 30 px pills: the library default would overflow a 300 px tall panel.
         * The active pill fill/radius belongs to the chip bar. */
        lv_obj_set_style_min_height(chip, 0, 0);
        lv_obj_set_height(chip, 30);
        ps_ui_text_font(chip, &lv_font_montserrat_12);
        ps_ui_text_font(lv_obj_get_child(chip, 0), &lv_font_montserrat_12);
    }
    return bar;
}

void ps_ui_segment_fill(lv_obj_t *bar) {
    if (!bar)
        return;
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
        lv_obj_t *chip = lv_obj_get_child(bar, (int32_t)i);
        lv_obj_set_width(chip, 0);
        lv_obj_set_flex_grow(chip, 1);
    }
}

lv_obj_t *ps_ui_segment_compact(lv_obj_t *parent, const char *const *labels, uint8_t count,
                                uint8_t selected, lv_event_cb_t cb) {
    lv_obj_t *bar = ps_ui_segment(parent, labels, count, selected, cb);
    if (!bar)
        return NULL;
    lv_obj_set_width(bar, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(bar, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
        lv_obj_t *chip = lv_obj_get_child(bar, (int32_t)i);
        lv_obj_set_height(chip, 26);
        lv_obj_set_ext_click_area(chip, 6);
        ps_ui_text_font(chip, &lv_font_montserrat_10);
        ps_ui_text_font(lv_obj_get_child(chip, 0), &lv_font_montserrat_10);
    }
    return bar;
}

lv_obj_t *ps_ui_flat_box(lv_obj_t *parent, int32_t height, m3e_role_t bg, bool outline) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, true);
    lv_obj_set_height(box, height);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, 0, 0);
    m3e_style_apply_bg(box, bg);
    if (outline)
        m3e_style_apply_outline(box, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(box, M3E_SHAPE_FULL);
    return box;
}

static uint32_t tab_motion_duration(void) {
    const ps_ui_model *model = ps_ui_model_get();
    if (!model || !model->animations || model->motion_level == 0)
        return 0;
    return m3e_motion_duration(M3E_SPRING_EFFECTS, 160);
}

void ps_ui_segment_select(lv_obj_t *bar, uint32_t previous, uint32_t active) {
    m3e_chip_bar_select(bar, previous, active, tab_motion_duration());
}

static void pane_fade(void *pane, int32_t progress) {
    lv_obj_set_style_opa(pane, (lv_opa_t)progress, 0);
    lv_obj_set_style_translate_x(pane, (LV_OPA_COVER - progress) / 32, 0);
}

void ps_ui_tab_transition(lv_obj_t *pane) {
    if (!pane)
        return;
    lv_anim_delete(pane, pane_fade);
    uint32_t duration = tab_motion_duration();
    if (!duration) {
        pane_fade(pane, LV_OPA_COVER);
        return;
    }
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, pane);
    lv_anim_set_exec_cb(&anim, pane_fade);
    lv_anim_set_values(&anim, LV_OPA_70, LV_OPA_COVER);
    lv_anim_set_duration(&anim, duration);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_start(&anim);
}
