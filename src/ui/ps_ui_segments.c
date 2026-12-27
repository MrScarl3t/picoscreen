/*
 * Purpose: segmented pill bars, chip labels, and status tags and badges.
 * Ownership: creates children of the caller's parent; caller owns the tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: borrowed LVGL objects; badge state is freed with its widget.
 * Related: ui/ps_ui_util.h, ui/widgets/ps_ui_inputs.h
 */
#include "ui/ps_ui_util.h"

#include "m3_tpl_badge.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_ui_widgets.h"

static const lv_style_const_prop_t s_chip_props[] = {
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER),
    LV_STYLE_CONST_BORDER_WIDTH(0),
    LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE),
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_chip_style, s_chip_props);

lv_obj_t *ps_ui_chip(lv_obj_t *parent, const char *text, ps_ui_m3_role_t bg_role,
                     ps_ui_m3_role_t fg_role) {
    lv_obj_t *chip = ps_ui_m3_label_create(parent, text, PS_UI_M3_TEXT_MICRO, fg_role);
    if (!chip)
        return NULL;
    lv_obj_add_style(chip, ps_ui_m3_bg_style(bg_role), 0);
    lv_obj_add_style(chip, &s_chip_style, 0);
    ps_ui_m3_num(chip, LV_STYLE_PAD_LEFT, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(chip, LV_STYLE_PAD_RIGHT, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(chip, LV_STYLE_PAD_TOP, ps_ui_m3_space(1), 0);
    ps_ui_m3_num(chip, LV_STYLE_PAD_BOTTOM, ps_ui_m3_space(1), 0);
    return chip;
}

lv_obj_t *ps_ui_text_tag(lv_obj_t *parent, const char *text, ps_ui_m3_role_t bg_role,
                         ps_ui_m3_role_t fg_role) {
    lv_obj_t *tag = lv_obj_create(parent);
    if (!tag)
        return NULL;
    lv_obj_set_size(tag, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(tag, false);
    lv_obj_set_clickable(tag, false);
    lv_obj_set_event_bubble(tag, true);
    lv_obj_set_flex_flow(tag, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tag, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_style_apply_fill(tag, bg_role);
    lv_obj_add_style(tag, &s_chip_style, 0);
    ps_ui_pad(tag, ps_ui_m3_space(1), 0, 0);
    ps_ui_pad_horizontal(tag, ps_ui_m3_space(2));

    lv_obj_t *label = ps_ui_m3_label_create(tag, text, PS_UI_M3_TEXT_MICRO, fg_role);
    if (!label) {
        lv_obj_delete(tag);
        return NULL;
    }
    lv_obj_set_event_bubble(label, true);
    return tag;
}

static void status_badge_deleted(lv_event_t *e) {
    m3_tpl_badge_state_t *state = lv_event_get_user_data(e);
    /* The template's earlier delete callback clears its root and timer. */
    m3_tpl_badge_destroy(state);
    lv_free(state);
}

lv_obj_t *ps_ui_status_badge(lv_obj_t *parent, bool dot, uint32_t count) {
    m3_tpl_badge_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    const m3_tpl_badge_cfg_t cfg = {.variant = dot ? M3_BADGE_DOT : M3_BADGE_COUNT, .count = count};
    lv_obj_t *badge = m3_tpl_badge_create(parent, ps_ui_m3_context(), state, &cfg);
    if (!badge || !lv_obj_add_event_cb(badge, status_badge_deleted, LV_EVENT_DELETE, state)) {
        m3_tpl_badge_destroy(state);
        lv_free(state);
        return NULL;
    }
    if (!dot && count == 0) {
        ps_ui_m3_role(badge, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_SURFACE_CONTAINER, 0);
        ps_ui_m3_role(state->label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE_VARIANT, 0);
    }
    return badge;
}

static lv_obj_t *segment_create(lv_obj_t *parent, const char *const *labels, uint32_t count,
                                uint32_t active, lv_event_cb_t cb, bool compact) {
    lv_obj_t *bar = ps_ui_m3_connected_group_create(parent);
    if (!bar)
        return NULL;
    if (compact)
        lv_obj_set_width(bar, LV_SIZE_CONTENT);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *chip =
            ps_ui_m3_connected_group_add(bar, labels[i], i == active, cb, (void *)(intptr_t)i);
        if (!chip)
            break;
        lv_obj_set_height(chip, compact ? 26 : ps_ui_m3_scale_px(30));
        ps_ui_m3_button_extend_in_row(chip, compact ? 12 : 10);
    }
    return bar;
}

lv_obj_t *ps_ui_segment(lv_obj_t *parent, const char *const *labels, uint32_t count,
                        uint32_t active, lv_event_cb_t cb) {
    return segment_create(parent, labels, count, active, cb, false);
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
        lv_obj_t *text = lv_obj_get_child(chip, 0);
        lv_obj_set_width(text, LV_PCT(100));
        lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
    }
}

lv_obj_t *ps_ui_segment_compact(lv_obj_t *parent, const char *const *labels, uint8_t count,
                                uint8_t selected, lv_event_cb_t cb) {
    return segment_create(parent, labels, count, selected, cb, true);
}

static uint32_t tab_motion_duration(void) {
    const ps_ui_model *model = ps_ui_model_get();
    if (!model || !model->animations || model->motion_level == 0)
        return 0;
    return ps_ui_m3_motion_duration(PS_UI_M3_SPRING_EFFECTS, 160);
}

void ps_ui_segment_select(lv_obj_t *bar, uint32_t previous, uint32_t active) {
    ps_ui_m3_connected_group_select(bar, active, previous != active && tab_motion_duration() != 0);
}

static void pane_fade(void *pane, int32_t progress) {
    int32_t tx = (LV_OPA_COVER - progress) / 32;
    ps_ui_m3_num(pane, LV_STYLE_OPA, progress, 0);
    if (lv_obj_get_style_translate_x(pane, 0) != tx)
        ps_ui_m3_num(pane, LV_STYLE_TRANSLATE_X, tx, 0);
}

void ps_ui_tab_transition(lv_obj_t *pane) {
    if (!pane)
        return;
    lv_anim_delete(pane, pane_fade);
    uint32_t duration = tab_motion_duration();
    if (!duration) {
        if (lv_obj_get_style_opa(pane, 0) != LV_OPA_COVER)
            ps_ui_m3_num(pane, LV_STYLE_OPA, LV_OPA_COVER, 0);
        if (lv_obj_get_style_translate_x(pane, 0) != 0)
            ps_ui_m3_num(pane, LV_STYLE_TRANSLATE_X, 0, 0);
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
